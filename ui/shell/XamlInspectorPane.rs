module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    // Blend-Grade XAML Inspector State & Property Pegs (Section 2.6)
    public string _xamlInspBrushTarget = "Background";
    public string _xamlInspBrushMode = "Solid";
    public string _xamlInspParentTag = "";
    public string _xamlInspFilterQuery = "";
    public string _xamlLastInspectedTag = "";
    public int _xamlLastInspectedLine1 = 1;
    public int _xamlLastBrushAutoElemId = -999;
    public TextBox _xamlInspFilterBox;
    public string[] _xamlPropNames;
    public string[] _xamlPropVals;
    public bool[] _xamlPropExplicit;
    public int[] _xamlPropSourceKinds; // 0=Default, 1=Local, 2=Resource, 3=Binding, 4=TemplateBinding, 5=Animated

    // Margin Anchor Chain Mirror
    public bool _xamlHasMarginAnchors = false;
    public bool _xamlAnchorLeft = true;
    public bool _xamlAnchorTop = true;
    public bool _xamlAnchorRight = false;
    public bool _xamlAnchorBottom = false;
    public float _xamlAnchorDistL = 0.0f;
    public float _xamlAnchorDistT = 0.0f;
    public float _xamlAnchorDistR = 0.0f;
    public float _xamlAnchorDistB = 0.0f;
    public float _xamlAnchorRefX = 0.0f;
    public float _xamlAnchorRefY = 0.0f;
    public float _xamlAnchorRefW = 0.0f;
    public float _xamlAnchorRefH = 0.0f;

    public void HostSetXamlParentContainerTag(string parentTag) {
        this._xamlInspParentTag = parentTag == null ? "" : parentTag;
    }

    public void HostSetXamlMarginAnchors(
        bool hasAnchors,
        bool leftLock, bool topLock, bool rightLock, bool bottomLock,
        float dL, float dT, float dR, float dB,
        float refX, float refY, float refW, float refH) {
        this._xamlHasMarginAnchors = hasAnchors;
        this._xamlAnchorLeft = leftLock;
        this._xamlAnchorTop = topLock;
        this._xamlAnchorRight = rightLock;
        this._xamlAnchorBottom = bottomLock;
        this._xamlAnchorDistL = dL;
        this._xamlAnchorDistT = dT;
        this._xamlAnchorDistR = dR;
        this._xamlAnchorDistB = dB;
        this._xamlAnchorRefX = refX;
        this._xamlAnchorRefY = refY;
        this._xamlAnchorRefW = refW;
        this._xamlAnchorRefH = refH;
        if (this.XamlAdornerCanvas != null) {
            this.XamlAdornerCanvas.InvalidateDraw();
        }
    }

    public void HostAddXamlElementPropEx(string attrName, string attrVal, bool isExisting, int sourceKind) {
        if (this._xamlPropNames == null) {
            this._xamlPropNames = new string[0];
            this._xamlPropVals = new string[0];
            this._xamlPropExplicit = new bool[0];
            this._xamlPropSourceKinds = new int[0];
        }
        this._xamlPropNames.Push(attrName == null ? "" : attrName);
        this._xamlPropVals.Push(attrVal == null ? "" : attrVal);
        this._xamlPropExplicit.Push(isExisting);
        this._xamlPropSourceKinds.Push(sourceKind);
    }

    public string FindStagedXamlPropVal(string propName, string fallback) {
        if (this._xamlPropNames == null) { return fallback; }
        for (int i = 0; i < this._xamlPropNames.Length; i += 1) {
            if (this._xamlPropNames[i] == propName) {
                return this._xamlPropVals[i] == null ? fallback : this._xamlPropVals[i];
            }
        }
        return fallback;
    }

    public int FindStagedXamlPropSource(string propName) {
        if (this._xamlPropNames == null) { return 0; }
        for (int i = 0; i < this._xamlPropNames.Length; i += 1) {
            if (this._xamlPropNames[i] == propName) {
                return this._xamlPropSourceKinds[i];
            }
        }
        return 0;
    }

    public int HostGetXamlPropertyPegKind(string propName) {
        return this.FindStagedXamlPropSource(propName == null ? "" : propName);
    }

    public void CommitXamlAttrEdit(int elemId, string attrName, string nextVal) {
        string enc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(elemId)) +
                     this.EncodePayloadPair("propPath", attrName) +
                     this.EncodePayloadPair("textPayload", nextVal == null ? "" : nextVal);
        this.DispatchCommand("xaml_set_attr", enc);
    }

    public void RemoveXamlAttrEdit(int elemId, string attrName) {
        string enc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(elemId)) +
                     this.EncodePayloadPair("propPath", attrName);
        this.DispatchCommand("xaml_remove_attr", enc);
    }

    public Button BuildPropertyPegButton(int elemId, string attrName, int sourceKind, string curVal) {
        var self = this;
        int capId = elemId;
        string capAttr = attrName;
        string capVal = curVal == null ? "" : curVal;

        var pegBtn = new Button();
        pegBtn.Width = 14.0f;
        pegBtn.Height = 14.0f;
        pegBtn.Padding = new Thickness(0.0f);
        pegBtn.CornerRadius = new CornerRadius(2.0f);
        pegBtn.BorderThickness = new Thickness(1.0f);
        pegBtn.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(pegBtn, "Theme.Transparent");
        this.BindThemeBorder(pegBtn, "Theme.Transparent");
        this.MarkButtonLocalChrome(pegBtn);

        var pegSquare = new Border();
        pegSquare.Width = 8.0f;
        pegSquare.Height = 8.0f;
        pegSquare.CornerRadius = new CornerRadius(1.5f);
        pegSquare.HorizontalAlignment = HorizontalAlignment.Center;
        pegSquare.VerticalAlignment = VerticalAlignment.Center;

        string tip = attrName + " — Default / Inherited (Click for Property Source Menu)";
        if (sourceKind == 0) {
            pegSquare.BorderThickness = new Thickness(1.2f);
            pegSquare.BorderBrush = new SolidColorBrush("#FF6B7280");
            pegSquare.Background = new SolidColorBrush("#00000000");
        } else if (sourceKind == 1) {
            pegSquare.BorderThickness = new Thickness(1.0f);
            pegSquare.BorderBrush = new SolidColorBrush("#FFFFFFFF");
            pegSquare.Background = new SolidColorBrush("#FFFFFFFF");
            tip = attrName + " — Local Value (" + capVal + ")";
        } else if (sourceKind == 2) {
            pegSquare.BorderThickness = new Thickness(1.0f);
            pegSquare.BorderBrush = new SolidColorBrush("#FF22C55E");
            pegSquare.Background = new SolidColorBrush("#FF22C55E");
            tip = attrName + " — Resource Reference (" + capVal + ")";
        } else if (sourceKind == 3) {
            pegSquare.BorderThickness = new Thickness(1.0f);
            pegSquare.BorderBrush = new SolidColorBrush("#FFF59E0B");
            pegSquare.Background = new SolidColorBrush("#FFF59E0B");
            tip = attrName + " — Data Binding (" + capVal + ")";
        } else if (sourceKind == 4) {
            pegSquare.BorderThickness = new Thickness(1.0f);
            pegSquare.BorderBrush = new SolidColorBrush("#FF06B6D4");
            pegSquare.Background = new SolidColorBrush("#FF06B6D4");
            tip = attrName + " — TemplateBinding (" + capVal + ")";
        } else {
            pegSquare.BorderThickness = new Thickness(1.0f);
            pegSquare.BorderBrush = new SolidColorBrush("#FFA855F7");
            pegSquare.Background = new SolidColorBrush("#FFA855F7");
            tip = attrName + " — Animated / VSM Driven";
        }
        pegBtn.SetContent(pegSquare);
        pegBtn.SetToolTip(tip);

        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        var miReset = new MenuItem("Reset to Default (Remove Attribute)");
        miReset.Click += (object s, RoutedEventArgs e) => {
            self.RemoveXamlAttrEdit(capId, capAttr);
        };
        cm.AddItem(miReset);

        var miBind = new MenuItem("Create Data Binding ({Binding " + capAttr + "})");
        miBind.Click += (object s, RoutedEventArgs e) => {
            self.CommitXamlAttrEdit(capId, capAttr, "{Binding " + capAttr + ", Mode=OneWay}");
        };
        cm.AddItem(miBind);

        var miTplBind = new MenuItem("TemplateBinding {" + capAttr + "}");
        miTplBind.Click += (object s, RoutedEventArgs e) => {
            self.CommitXamlAttrEdit(capId, capAttr, "{TemplateBinding " + capAttr + "}");
        };
        cm.AddItem(miTplBind);

        var miDynAccent = new MenuItem("Use {DynamicResource Theme.Accent}");
        miDynAccent.Click += (object s, RoutedEventArgs e) => {
            self.CommitXamlAttrEdit(capId, capAttr, "{DynamicResource Theme.Accent}");
        };
        cm.AddItem(miDynAccent);

        var miDynText = new MenuItem("Use {DynamicResource Theme.TextPrimary}");
        miDynText.Click += (object s, RoutedEventArgs e) => {
            self.CommitXamlAttrEdit(capId, capAttr, "{DynamicResource Theme.TextPrimary}");
        };
        cm.AddItem(miDynText);

        var miDynPanel = new MenuItem("Use {DynamicResource Theme.BgPanel}");
        miDynPanel.Click += (object s, RoutedEventArgs e) => {
            self.CommitXamlAttrEdit(capId, capAttr, "{DynamicResource Theme.BgPanel}");
        };
        cm.AddItem(miDynPanel);

        pegBtn.ContextMenu = cm;
        pegBtn.Click += (object s, RoutedEventArgs e) => {
            cm.PlacementTarget = pegBtn;
            cm.IsOpen = true;
        };
        return pegBtn;
    }

    public TextBox MakeCompactXamlTextBox(string initText, string placeholder, float fontSize) {
        var box = new TextBox();
        box.MinWidth = 0.0f;
        box.MinHeight = 0.0f;
        box.Text = initText == null ? "" : initText;
        if (placeholder != null && placeholder.Length > 0) {
            box.PlaceholderText = placeholder;
        }
        box.Height = 22.0f;
        box.FontSize = fontSize;
        box.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        box.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
        return box;
    }

    public Grid MakeBlendPropRow(int elemId, string attrName, string curVal, int sourceKind) {
        var self = this;
        int capId = elemId;
        string capAttr = attrName;
        string origVal = curVal == null ? "" : curVal;

        var row = new Grid();
        row.SetColumnDefinitions("96,*,16");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock(attrName);
        lbl.FontSize = 10.5f;
        lbl.FontWeight = sourceKind != 0 ? "Bold" : "Normal";
        this.BindThemeForeground(lbl, sourceKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        lbl.SetToolTip(attrName);
        UIElement.SetGridColumn(lbl, 0);

        TextBox box = this.MakeCompactXamlTextBox(origVal, "Auto / Default", 10.5f);
        UIElement.SetGridColumn(box, 1);
        box.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                string nv = box.Text == null ? "" : box.Text.Trim();
                if (nv.Length == 0 && origVal.Length > 0) {
                    self.RemoveXamlAttrEdit(capId, capAttr);
                } else {
                    self.CommitXamlAttrEdit(capId, capAttr, nv);
                }
                ke.Handled = true;
            }
        };
        box.LostFocus += (object s, RoutedEventArgs re) => {
            string v = box.Text == null ? "" : box.Text;
            if (v != origVal) {
                if (v.Trim().Length == 0 && origVal.Length > 0) {
                    self.RemoveXamlAttrEdit(capId, capAttr);
                } else {
                    self.CommitXamlAttrEdit(capId, capAttr, v);
                }
            }
        };

        Button peg = this.BuildPropertyPegButton(elemId, attrName, sourceKind, origVal);
        UIElement.SetGridColumn(peg, 2);

        row.AddChild(lbl);
        row.AddChild(box);
        row.AddChild(peg);
        return row;
    }

    public Grid MakeCompactDualPropRow(int elemId, string lblA, string propA, string phA, string lblB, string propB, string phB) {
        var self = this;
        int capId = elemId;
        string valA = this.FindStagedXamlPropVal(propA, "");
        int srcA = this.FindStagedXamlPropSource(propA);
        string valB = this.FindStagedXamlPropVal(propB, "");
        int srcB = this.FindStagedXamlPropSource(propB);

        var grid = new Grid();
        grid.SetColumnDefinitions("*,6,*");

        string[] props = new string[2];
        props[0] = propA; props[1] = propB;
        string[] lbls = new string[2];
        lbls[0] = lblA; lbls[1] = lblB;
        string[] vals = new string[2];
        vals[0] = valA; vals[1] = valB;
        string[] phs = new string[2];
        phs[0] = phA; phs[1] = phB;
        int[] srcs = new int[2];
        srcs[0] = srcA; srcs[1] = srcB;

        for (int ci = 0; ci < 2; ci += 1) {
            string capP = props[ci];
            string origV = vals[ci] == null ? "" : vals[ci];
            var sub = new Grid();
            sub.SetColumnDefinitions("28,*,15");
            sub.ColumnSpacing = 3.0f;
            UIElement.SetGridColumn(sub, ci == 0 ? 0 : 2);

            var lb = new TextBlock(lbls[ci]);
            lb.FontSize = 10.0f;
            lb.FontWeight = srcs[ci] != 0 ? "Bold" : "Normal";
            this.BindThemeForeground(lb, srcs[ci] != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
            lb.VerticalAlignment = VerticalAlignment.Center;
            lb.SetToolTip(capP);
            UIElement.SetGridColumn(lb, 0);

            TextBox tb = this.MakeCompactXamlTextBox(origV, phs[ci], 10.0f);
            UIElement.SetGridColumn(tb, 1);
            tb.KeyDown += (object s, KeyEventArgs ke) => {
                if (ke.Key == KeyCode.Enter) {
                    string nv = tb.Text == null ? "" : tb.Text.Trim();
                    if (nv.Length == 0) { self.RemoveXamlAttrEdit(capId, capP); }
                    else { self.CommitXamlAttrEdit(capId, capP, nv); }
                    ke.Handled = true;
                }
            };
            tb.LostFocus += (object s, RoutedEventArgs re) => {
                string nv = tb.Text == null ? "" : tb.Text.Trim();
                if (nv != origV) {
                    if (nv.Length == 0) { self.RemoveXamlAttrEdit(capId, capP); }
                    else { self.CommitXamlAttrEdit(capId, capP, nv); }
                }
            };

            Button pg = this.BuildPropertyPegButton(elemId, capP, srcs[ci], origV);
            UIElement.SetGridColumn(pg, 2);

            sub.AddChild(lb);
            sub.AddChild(tb);
            sub.AddChild(pg);
            grid.AddChild(sub);
        }
        return grid;
    }

    public Grid MakeSegmentedEnumRow(int elemId, string labelTxt, string propName, string[] values, string[] shortLabels, string defaultFallback) {
        var self = this;
        int capId = elemId;
        string capProp = propName;
        string curVal = this.FindStagedXamlPropVal(propName, "");
        int srcKind = this.FindStagedXamlPropSource(propName);
        string activeVal = curVal.Length > 0 ? curVal : defaultFallback;

        var row = new Grid();
        row.SetColumnDefinitions("66,*,16");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock(labelTxt);
        lbl.FontSize = 10.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        lbl.SetToolTip(propName);
        UIElement.SetGridColumn(lbl, 0);

        var segGrid = new Grid();
        string colSpec = "";
        for (int i = 0; i < values.Length; i += 1) {
            if (i > 0) { colSpec = colSpec + ","; }
            colSpec = colSpec + "*";
        }
        segGrid.SetColumnDefinitions(colSpec);
        segGrid.ColumnSpacing = 2.0f;
        UIElement.SetGridColumn(segGrid, 1);

        for (int vi = 0; vi < values.Length && vi < shortLabels.Length; vi += 1) {
            string capV = values[vi];
            bool isOn = (activeVal == capV);
            bool isExplicitOn = (curVal == capV);
            var b = new Button();
            b.SetContent(shortLabels[vi]);
            b.Height = 20.0f;
            b.FontSize = 9.5f;
            b.Padding = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);
            b.CornerRadius = new CornerRadius(3.0f);
            b.BorderThickness = new Thickness(1.0f);
            b.SetToolTip(propName + " = \"" + capV + "\"");
            this.BindThemeBackground(b, isExplicitOn ? "Theme.Accent" : (isOn ? "Theme.AccentSubtle" : "Theme.BgInput"));
            this.BindThemeBorder(b, isOn ? "Theme.BorderStrong" : "Theme.BorderSubtle");
            this.BindThemeForeground(b, isExplicitOn ? "Theme.TextOnAccent" : (isOn ? "Theme.AccentHover" : "Theme.TextSecondary"));
            this.MarkButtonLocalChrome(b);
            UIElement.SetGridColumn(b, vi);
            b.Click += (object s, RoutedEventArgs e) => {
                self.CommitXamlAttrEdit(capId, capProp, capV);
            };
            segGrid.AddChild(b);
        }

        Button peg = this.BuildPropertyPegButton(elemId, propName, srcKind, curVal);
        UIElement.SetGridColumn(peg, 2);

        row.AddChild(lbl);
        row.AddChild(segGrid);
        row.AddChild(peg);
        return row;
    }

    public string ParseThicknessSide(string raw, int sideIdx) {
        if (raw == null || raw.Length == 0) { return "0"; }
        string norm = raw.Replace(" ", ",");
        string[] parts = norm.Split(",");
        var vals = new string[0];
        for (int i = 0; i < parts.Length; i += 1) {
            if (parts[i].Length > 0) { vals.Push(parts[i]); }
        }
        if (vals.Length == 0) { return "0"; }
        if (vals.Length == 1) { return vals[0]; }
        if (vals.Length == 2) { return (sideIdx == 0 || sideIdx == 2) ? vals[0] : vals[1]; }
        if (sideIdx < vals.Length) { return vals[sideIdx]; }
        return "0";
    }

    public string FormatCleanNumberStr(string s) {
        if (s == null || s.Length == 0) { return "0"; }
        int dot = s.IndexOf(".");
        if (dot < 0) { return s; }
        float fv = ParseUtil.ParseFloat(s, -99999.0f);
        if (fv > -99990.0f) {
            int ri = EditorMath.RoundToInt(fv);
            if (Math.Absf(fv - (float)ri) < 0.05f) {
                return EditorMath.IntToStr(ri);
            }
            int tenths = EditorMath.RoundToInt(fv * 10.0f);
            return this.FloatToStr((float)tenths * 0.1f);
        }
        return s;
    }

    public void CommitThicknessSideEdit(int elemId, string attrName, string curRaw, int sideIdx, string nextSideVal) {
        string l = this.FormatCleanNumberStr(this.ParseThicknessSide(curRaw, 0));
        string t = this.FormatCleanNumberStr(this.ParseThicknessSide(curRaw, 1));
        string r = this.FormatCleanNumberStr(this.ParseThicknessSide(curRaw, 2));
        string b = this.FormatCleanNumberStr(this.ParseThicknessSide(curRaw, 3));
        string clean = (nextSideVal == null || nextSideVal.Trim().Length == 0) ? "0" : nextSideVal.Trim();
        if (sideIdx == 0) { l = clean; }
        else if (sideIdx == 1) { t = clean; }
        else if (sideIdx == 2) { r = clean; }
        else { b = clean; }
        if (l == t && t == r && r == b) {
            this.CommitXamlAttrEdit(elemId, attrName, l);
        } else {
            this.CommitXamlAttrEdit(elemId, attrName, l + "," + t + "," + r + "," + b);
        }
    }

    public TextBox MakeMiniBoxSideInput(int elemId, string attrName, string curRaw, int sideIdx) {
        var self = this;
        int capId = elemId;
        string capAttr = attrName;
        string capRaw = curRaw == null ? "" : curRaw;
        int capSide = sideIdx;
        string initSide = this.FormatCleanNumberStr(this.ParseThicknessSide(capRaw, sideIdx));

        string[] sideNames = new string[4];
        sideNames[0] = "Left"; sideNames[1] = "Top"; sideNames[2] = "Right"; sideNames[3] = "Bottom";

        var tb = new TextBox();
        tb.MinWidth = 0.0f;
        tb.MinHeight = 0.0f;
        tb.Text = initSide;
        tb.Width = 46.0f;
        tb.Height = 20.0f;
        tb.FontSize = 10.0f;
        tb.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        tb.Padding = new Thickness(4.0f, 1.0f, 4.0f, 1.0f);
        tb.HorizontalAlignment = HorizontalAlignment.Center;
        tb.VerticalAlignment = VerticalAlignment.Center;
        tb.SetToolTip(attrName + "." + sideNames[sideIdx]);
        tb.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                self.CommitThicknessSideEdit(capId, capAttr, capRaw, capSide, tb.Text);
                ke.Handled = true;
            }
        };
        tb.LostFocus += (object s, RoutedEventArgs re) => {
            string nv = tb.Text == null ? "0" : tb.Text.Trim();
            if (nv != initSide) {
                self.CommitThicknessSideEdit(capId, capAttr, capRaw, capSide, nv);
            }
        };
        return tb;
    }

    public void RebuildBlendXamlInspector(string tagName, int elemId, int line1) {
        if (this._xamlPropsPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._xamlPropsPanel);
        this._xamlLastInspectedTag = tagName == null ? "" : tagName;
        this._xamlLastInspectedLine1 = line1;
        if (elemId < 0) {
            var emptyCard = this.MakeCtxCardBorder();
            var emptyTb = new TextBlock("Select an element on the XAML Artboard or in Objects & Timeline to inspect layout, brushes, typography, and bindings.");
            emptyTb.FontSize = 10.5f;
            emptyTb.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            emptyCard.Child = emptyTb;
            this._xamlPropsPanel.AddChild(emptyCard);
            return;
        }

        var self = this;
        int capId = elemId;
        string safeTag = tagName == null ? "Element" : tagName;

        // Auto-select Foreground tab when switching onto a TextBlock with no Background
        if (elemId != this._xamlLastBrushAutoElemId) {
            this._xamlLastBrushAutoElemId = elemId;
            if (safeTag == "TextBlock") {
                string bgCheck = this.FindStagedXamlPropVal("Background", "");
                if (bgCheck.Length == 0) {
                    this._xamlInspBrushTarget = "Foreground";
                }
            } else if (this._xamlInspBrushTarget == "Foreground") {
                string bgHas = this.FindStagedXamlPropVal("Background", "");
                if (bgHas.Length > 0) {
                    this._xamlInspBrushTarget = "Background";
                }
            }
        }

        // ====================================================================
        // Card 0: Element Identity Header & Quick Actions
        // ====================================================================
        var idCard = this.MakeCtxCardBorder();
        var idStack = new StackPanel();
        idStack.Orientation = Orientation.Vertical;
        idStack.Spacing = 5.0f;

        var idTopRow = new Grid();
        idTopRow.SetColumnDefinitions("*,Auto");

        var tagRow = new StackPanel();
        tagRow.Orientation = Orientation.Horizontal;
        tagRow.Spacing = 5.0f;
        tagRow.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(tagRow, 0);

        string tagIcon = "xaml";
        if (safeTag == "Grid") { tagIcon = "layout_grid"; }
        else if (safeTag == "StackPanel" || safeTag == "WrapPanel") { tagIcon = "widget_stack"; }
        else if (safeTag == "Button") { tagIcon = "widget_btn"; }
        else if (safeTag == "TextBlock" || safeTag == "TextBox") { tagIcon = "widget_text"; }
        else if (safeTag == "Border") { tagIcon = "shape_rect"; }
        else if (safeTag == "Image" || safeTag == "RenderTargetView") { tagIcon = "media_img"; }
        tagRow.AddChild(this.MakeVectorIcon(tagIcon, 13.0f, "Theme.AccentHover"));

        var tagBadge = new TextBlock("<" + safeTag + ">");
        tagBadge.FontSize = 11.5f;
        tagBadge.FontWeight = "Bold";
        tagBadge.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        this.BindThemeForeground(tagBadge, "Theme.TextPrimary");
        tagBadge.VerticalAlignment = VerticalAlignment.Center;
        tagRow.AddChild(tagBadge);

        var btnGotoLine = this.MakeTinyButton("Ln " + EditorMath.IntToStr(line1), "Jump to XAML Source Line " + EditorMath.IntToStr(line1), "Theme.BgInput", "Theme.AccentHover", "");
        this.MarkButtonLocalChrome(btnGotoLine);
        int capLine = line1;
        btnGotoLine.Click += (object s, RoutedEventArgs e) => {
            if (self.XamlCodeWorkbench != null && capLine >= 1) {
                self._suppressXamlCaretEvents = true;
                self.XamlCodeWorkbench.SetCaretPosition(capLine - 1, 0);
                self._suppressXamlCaretEvents = false;
                self.XamlCodeWorkbench.Focus();
                self.UpdateXamlCodeFooterCaret();
            }
        };
        tagRow.AddChild(btnGotoLine);

        var quickActRow = new StackPanel();
        quickActRow.Orientation = Orientation.Horizontal;
        quickActRow.Spacing = 2.0f;
        UIElement.SetGridColumn(quickActRow, 1);

        var btnDup = this.MakeIconButton("duplicate", "Duplicate Element (Ctrl+D)", "Theme.BgInput", "Theme.TextSecondary", "xaml_duplicate_selected");
        btnDup.Width = 22.0f; btnDup.Height = 20.0f;
        this.MarkButtonLocalChrome(btnDup);

        var btnWrapG = this.MakeIconButton("layout_grid", "Wrap in <Grid> (Ctrl+G)", "Theme.BgInput", "Theme.AccentHover", "");
        btnWrapG.Width = 22.0f; btnWrapG.Height = 20.0f;
        this.MarkButtonLocalChrome(btnWrapG);
        btnWrapG.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "Grid"));
        };

        var btnUnwrap = this.MakeIconButton("unwrap", "Unwrap Container (Ctrl+Shift+G)", "Theme.BgInput", "Theme.TextSecondary", "xaml_unwrap_selected");
        btnUnwrap.Width = 22.0f; btnUnwrap.Height = 20.0f;
        this.MarkButtonLocalChrome(btnUnwrap);

        var btnDel = this.MakeIconButton("delete", "Delete Selected Element (Del)", "Theme.BgInput", "Theme.Danger", "xaml_delete_selected");
        btnDel.Width = 22.0f; btnDel.Height = 20.0f;
        this.MarkButtonLocalChrome(btnDel);

        quickActRow.AddChild(btnDup);
        quickActRow.AddChild(btnWrapG);
        quickActRow.AddChild(btnUnwrap);
        quickActRow.AddChild(btnDel);

        idTopRow.AddChild(tagRow);
        idTopRow.AddChild(quickActRow);
        idStack.AddChild(idTopRow);

        // x:Name + Visibility quick strip
        idStack.AddChild(this.MakeBlendPropRow(elemId, "x:Name", this.FindStagedXamlPropVal("x:Name", ""), this.FindStagedXamlPropSource("x:Name")));
        string[] visVals = new string[3];
        visVals[0] = "Visible"; visVals[1] = "Hidden"; visVals[2] = "Collapsed";
        string[] visLbls = new string[3];
        visLbls[0] = "Visible"; visLbls[1] = "Hidden"; visLbls[2] = "Collapsed";
        idStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Visibility", "Visibility", visVals, visLbls, "Visible"));

        idCard.Child = idStack;
        this._xamlPropsPanel.AddChild(idCard);

        // ====================================================================
        // Filtered Property Search Mode (if query entered in _xamlInspFilterBox)
        // ====================================================================
        string fq = this._xamlInspFilterQuery == null ? "" : this._xamlInspFilterQuery.Trim().ToLower();
        if (fq.Length > 0) {
            this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle("Filtered Properties (\"" + fq + "\")"));
            var fCard = this.MakeCtxCardBorder();
            var fStack = new StackPanel();
            fStack.Orientation = Orientation.Vertical;
            fStack.Spacing = 4.0f;
            int matchCount = 0;
            if (this._xamlPropNames != null) {
                for (int fi = 0; fi < this._xamlPropNames.Length; fi += 1) {
                    string pName = this._xamlPropNames[fi];
                    string pVal = this._xamlPropVals[fi];
                    if (pName.ToLower().Contains(fq) || (pVal != null && pVal.ToLower().Contains(fq))) {
                        fStack.AddChild(this.MakeBlendPropRow(elemId, pName, pVal, this._xamlPropSourceKinds[fi]));
                        matchCount += 1;
                    }
                }
            }
            if (matchCount == 0) {
                var noMatch = new TextBlock("No properties match \"" + fq + "\".");
                noMatch.FontSize = 10.5f;
                this.BindThemeForeground(noMatch, "Theme.TextMuted");
                fStack.AddChild(noMatch);
            }
            fCard.Child = fStack;
            this._xamlPropsPanel.AddChild(fCard);
            return;
        }

        // ====================================================================
        // Card 1: Brushes & Opacity (Background / Foreground / BorderBrush)
        // ====================================================================
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle("Brushes & Appearance"));
        var brushCard = this.MakeCtxCardBorder();
        var brushStack = new StackPanel();
        brushStack.Orientation = Orientation.Vertical;
        brushStack.Spacing = 5.0f;

        var targetTabs = new Grid();
        targetTabs.SetColumnDefinitions("*,*,*");
        targetTabs.ColumnSpacing = 3.0f;
        string[] bTargets = new string[3];
        bTargets[0] = "Background";
        bTargets[1] = "Foreground";
        bTargets[2] = "BorderBrush";
        for (int bi = 0; bi < 3; bi += 1) {
            string bt = bTargets[bi];
            string capBt = bt;
            bool isAct = (this._xamlInspBrushTarget == bt);
            string btVal = this.FindStagedXamlPropVal(bt, "");

            var tabBtn = new Button();
            tabBtn.Height = 22.0f;
            tabBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
            tabBtn.CornerRadius = new CornerRadius(4.0f);
            tabBtn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBackground(tabBtn, isAct ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeBorder(tabBtn, isAct ? "Theme.BorderStrong" : "Theme.BorderSubtle");
            this.MarkButtonLocalChrome(tabBtn);
            UIElement.SetGridColumn(tabBtn, bi);

            var tabContent = new StackPanel();
            tabContent.Orientation = Orientation.Horizontal;
            tabContent.Spacing = 4.0f;
            tabContent.HorizontalAlignment = HorizontalAlignment.Center;
            tabContent.VerticalAlignment = VerticalAlignment.Center;

            if (btVal.Length > 0 && btVal.StartsWith("#")) {
                var dot = new Border();
                dot.Width = 9.0f;
                dot.Height = 9.0f;
                dot.CornerRadius = new CornerRadius(2.0f);
                dot.BorderThickness = new Thickness(1.0f);
                dot.BorderBrush = new SolidColorBrush("#88FFFFFF");
                dot.Background = new SolidColorBrush(btVal);
                dot.VerticalAlignment = VerticalAlignment.Center;
                tabContent.AddChild(dot);
            }

            var tabLbl = new TextBlock(bt == "BorderBrush" ? "Border" : bt);
            tabLbl.FontSize = 10.0f;
            tabLbl.FontWeight = isAct ? "Bold" : "Normal";
            this.BindThemeForeground(tabLbl, isAct ? "Theme.TextOnAccent" : "Theme.TextSecondary");
            tabLbl.VerticalAlignment = VerticalAlignment.Center;
            tabContent.AddChild(tabLbl);

            tabBtn.SetContent(tabContent);
            tabBtn.SetToolTip("Edit " + bt + (btVal.Length > 0 ? (" (" + btVal + ")") : " (Unset)"));
            tabBtn.Click += (object s, RoutedEventArgs e) => {
                self._xamlInspBrushTarget = capBt;
                self.RebuildBlendXamlInspector(safeTag, capId, line1);
            };
            targetTabs.AddChild(tabBtn);
        }
        brushStack.AddChild(targetTabs);

        string activeBrushProp = this._xamlInspBrushTarget;
        string curBrushVal = this.FindStagedXamlPropVal(activeBrushProp, "");
        int curBrushSrc = this.FindStagedXamlPropSource(activeBrushProp);

        // 14 Curated HUD / Studio Color Swatches
        var swatchStrip = new WrapPanel();
        swatchStrip.Orientation = Orientation.Horizontal;
        string[] paletteHex = new string[14];
        paletteHex[0] = "#00000000";
        paletteHex[1] = "#AA090D16";
        paletteHex[2] = "#FF141923";
        paletteHex[3] = "#FF1E2636";
        paletteHex[4] = "#FF334155";
        paletteHex[5] = "#FF94A3B8";
        paletteHex[6] = "#FFFFFFFF";
        paletteHex[7] = "#FF2563EB";
        paletteHex[8] = "#FF38BDF8";
        paletteHex[9] = "#FF06B6D4";
        paletteHex[10] = "#FF22C55E";
        paletteHex[11] = "#FFF59E0B";
        paletteHex[12] = "#FFA855F7";
        paletteHex[13] = "#FFEF4444";
        for (int pi = 0; pi < 14; pi += 1) {
            string hx = paletteHex[pi];
            string capHx = hx;
            bool isCurrSw = (curBrushVal.ToUpper() == hx);
            var swBtn = new Button();
            swBtn.Width = 18.0f;
            swBtn.Height = 16.0f;
            swBtn.Margin = new Thickness(0.0f, 0.0f, 3.0f, 3.0f);
            swBtn.Padding = new Thickness(0.0f);
            swBtn.CornerRadius = new CornerRadius(3.0f);
            swBtn.BorderThickness = new Thickness(isCurrSw ? 1.8f : 1.0f);
            swBtn.Background = new SolidColorBrush(hx == "#00000000" ? "#FF0B0E14" : hx);
            this.BindThemeBorder(swBtn, isCurrSw ? "Theme.AccentHover" : "Theme.Border");
            if (hx == "#00000000") {
                var noneLbl = new TextBlock("×");
                noneLbl.FontSize = 9.5f;
                this.BindThemeForeground(noneLbl, "Theme.Danger");
                swBtn.SetContent(noneLbl);
            }
            this.MarkButtonLocalChrome(swBtn);
            swBtn.SetToolTip(hx == "#00000000" ? "Transparent (#00000000)" : hx);
            swBtn.Click += (object s, RoutedEventArgs e) => {
                self.CommitXamlAttrEdit(capId, activeBrushProp, capHx);
            };
            swatchStrip.AddChild(swBtn);
        }
        brushStack.AddChild(swatchStrip);

        // Quick Theme DynamicResource Chips
        var resChipRow = new WrapPanel();
        resChipRow.Orientation = Orientation.Horizontal;
        resChipRow.Spacing = 3.0f;
        string[] resKeys = new string[4];
        resKeys[0] = "Theme.Accent"; resKeys[1] = "Theme.BgPanel"; resKeys[2] = "Theme.TextPrimary"; resKeys[3] = "Theme.Border";
        string[] resShort = new string[4];
        resShort[0] = "{Accent}"; resShort[1] = "{BgPanel}"; resShort[2] = "{Text}"; resShort[3] = "{Border}";
        for (int ri = 0; ri < 4; ri += 1) {
            string fullExpr = "{DynamicResource " + resKeys[ri] + "}";
            string capExpr = fullExpr;
            var rBtn = this.MakeTinyButton(resShort[ri], "Bind " + activeBrushProp + " to " + fullExpr,
                curBrushVal == fullExpr ? "Theme.AccentSubtle" : "Theme.BgInput",
                curBrushVal == fullExpr ? "Theme.AccentHover" : "Theme.TextMuted", "");
            rBtn.Height = 19.0f;
            rBtn.FontSize = 9.5f;
            this.MarkButtonLocalChrome(rBtn);
            rBtn.Click += (object s, RoutedEventArgs e) => {
                self.CommitXamlAttrEdit(capId, activeBrushProp, capExpr);
            };
            resChipRow.AddChild(rBtn);
        }
        brushStack.AddChild(resChipRow);

        brushStack.AddChild(this.MakeBlendPropRow(elemId, activeBrushProp, curBrushVal, curBrushSrc));

        // Opacity + Quick Presets
        string curOp = this.FindStagedXamlPropVal("Opacity", "");
        var opPresetRow = new StackPanel();
        opPresetRow.Orientation = Orientation.Horizontal;
        opPresetRow.Spacing = 3.0f;
        var opQuickLbl = new TextBlock("Opacity Presets:");
        opQuickLbl.FontSize = 9.5f;
        opQuickLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(opQuickLbl, "Theme.TextMuted");
        opPresetRow.AddChild(opQuickLbl);
        string[] opVals = new string[4];
        opVals[0] = "0.25"; opVals[1] = "0.5"; opVals[2] = "0.8"; opVals[3] = "1.0";
        for (int oi = 0; oi < 4; oi += 1) {
            string capOp = opVals[oi];
            bool opOn = (curOp == capOp || (capOp == "1.0" && curOp.Length == 0));
            var ob = this.MakeTinyButton(capOp, "Set Opacity = " + capOp, opOn ? "Theme.AccentSubtle" : "Theme.BgInput", opOn ? "Theme.AccentHover" : "Theme.TextSecondary", "");
            ob.Height = 18.0f;
            ob.FontSize = 9.5f;
            this.MarkButtonLocalChrome(ob);
            ob.Click += (object s, RoutedEventArgs e) => {
                if (capOp == "1.0") { self.RemoveXamlAttrEdit(capId, "Opacity"); }
                else { self.CommitXamlAttrEdit(capId, "Opacity", capOp); }
            };
            opPresetRow.AddChild(ob);
        }
        brushStack.AddChild(opPresetRow);
        brushStack.AddChild(this.MakeBlendPropRow(elemId, "Opacity", curOp, this.FindStagedXamlPropSource("Opacity")));

        brushCard.Child = brushStack;
        this._xamlPropsPanel.AddChild(brushCard);

        // ====================================================================
        // Card 2: Layout & Box Model (Zero-Squash Architecture!)
        // ====================================================================
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle("Layout & Constraints"));
        var layoutCard = this.MakeCtxCardBorder();
        var layoutStack = new StackPanel();
        layoutStack.Orientation = Orientation.Vertical;
        layoutStack.Spacing = 5.0f;

        // 4 Anchor Chain Toggles + Auto Size Quick Reset
        var chainTopGrid = new Grid();
        chainTopGrid.SetColumnDefinitions("*,Auto");

        var chainRow = new StackPanel();
        chainRow.Orientation = Orientation.Horizontal;
        chainRow.Spacing = 3.0f;
        UIElement.SetGridColumn(chainRow, 0);
        var chainLbl = new TextBlock("Anchors:");
        chainLbl.FontSize = 10.0f;
        chainLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(chainLbl, "Theme.TextMuted");
        chainRow.AddChild(chainLbl);

        string[] edgeLabels = new string[4];
        edgeLabels[0] = "L"; edgeLabels[1] = "T"; edgeLabels[2] = "R"; edgeLabels[3] = "B";
        bool[] edgeStates = new bool[4];
        edgeStates[0] = this._xamlAnchorLeft;
        edgeStates[1] = this._xamlAnchorTop;
        edgeStates[2] = this._xamlAnchorRight;
        edgeStates[3] = this._xamlAnchorBottom;
        for (int ei = 0; ei < 4; ei += 1) {
            int capEdge = ei;
            bool locked = edgeStates[ei];
            var chBtn = this.MakeTinyButton(
                edgeLabels[ei],
                "Toggle " + edgeLabels[ei] + " Margin Anchor Chain (Left+Right = Stretch)",
                locked ? "Theme.Accent" : "Theme.BgInput",
                locked ? "Theme.TextOnAccent" : "Theme.TextMuted",
                "");
            chBtn.Height = 20.0f;
            this.MarkButtonLocalChrome(chBtn);
            chBtn.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                             self.EncodePayloadPair("extra.edgeIndex", EditorMath.IntToStr(capEdge));
                self.DispatchCommand("xaml_toggle_anchor_chain", enc);
            };
            chainRow.AddChild(chBtn);
        }

        var autoSizeBtn = this.MakeTinyButton("Auto W/H", "Clear Explicit Width & Height (Auto-Size)", "Theme.BgInput", "Theme.TextSecondary", "");
        autoSizeBtn.Height = 20.0f;
        autoSizeBtn.FontSize = 9.5f;
        this.MarkButtonLocalChrome(autoSizeBtn);
        UIElement.SetGridColumn(autoSizeBtn, 1);
        autoSizeBtn.Click += (object s, RoutedEventArgs e) => {
            self.RemoveXamlAttrEdit(capId, "Width");
            self.RemoveXamlAttrEdit(capId, "Height");
        };

        chainTopGrid.AddChild(chainRow);
        chainTopGrid.AddChild(autoSizeBtn);
        layoutStack.AddChild(chainTopGrid);

        // Visual MARGIN Box (Fixed 52,*,52 Columns + MinWidth=0 Inputs => Zero Squashing!)
        string curMargin = this.FindStagedXamlPropVal("Margin", "0,0,0,0");
        string curPadding = this.FindStagedXamlPropVal("Padding", "0,0,0,0");
        string curWStr = this.FormatCleanNumberStr(this.FindStagedXamlPropVal("Width", "Auto"));
        string curHStr = this.FormatCleanNumberStr(this.FindStagedXamlPropVal("Height", "Auto"));
        if (curWStr.Length == 0) { curWStr = "Auto"; }
        if (curHStr.Length == 0) { curHStr = "Auto"; }

        var outerBox = new Border();
        this.BindThemeBackground(outerBox, "Theme.BgCanvas");
        this.BindThemeBorder(outerBox, "Theme.Border");
        outerBox.BorderThickness = new Thickness(1.0f);
        outerBox.CornerRadius = new CornerRadius(5.0f);
        outerBox.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);

        var outerGrid = new Grid();
        outerGrid.SetRowDefinitions("22,36,22");
        outerGrid.SetColumnDefinitions("52,*,52");

        var mBadge = new TextBlock("MARGIN");
        mBadge.FontSize = 8.5f;
        mBadge.FontWeight = "Bold";
        this.BindThemeForeground(mBadge, "Theme.TextMuted");
        mBadge.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridRow(mBadge, 0);
        UIElement.SetGridColumn(mBadge, 0);
        outerGrid.AddChild(mBadge);

        TextBox mTop = this.MakeMiniBoxSideInput(elemId, "Margin", curMargin, 1);
        UIElement.SetGridRow(mTop, 0);
        UIElement.SetGridColumn(mTop, 1);
        outerGrid.AddChild(mTop);

        Button marginPeg = this.BuildPropertyPegButton(elemId, "Margin", this.FindStagedXamlPropSource("Margin"), curMargin);
        marginPeg.HorizontalAlignment = HorizontalAlignment.Right;
        UIElement.SetGridRow(marginPeg, 0);
        UIElement.SetGridColumn(marginPeg, 2);
        outerGrid.AddChild(marginPeg);

        TextBox mLeft = this.MakeMiniBoxSideInput(elemId, "Margin", curMargin, 0);
        UIElement.SetGridRow(mLeft, 1);
        UIElement.SetGridColumn(mLeft, 0);
        outerGrid.AddChild(mLeft);

        var centerBox = new Border();
        this.BindThemeBackground(centerBox, "Theme.BgSurface");
        this.BindThemeBorder(centerBox, "Theme.BorderStrong");
        centerBox.BorderThickness = new Thickness(1.0f);
        centerBox.CornerRadius = new CornerRadius(4.0f);
        centerBox.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        var centerLbl = new TextBlock("<" + safeTag + ">  " + curWStr + " × " + curHStr);
        centerLbl.FontSize = 9.5f;
        centerLbl.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        centerLbl.HorizontalAlignment = HorizontalAlignment.Center;
        centerLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(centerLbl, "Theme.AccentHover");
        centerBox.Child = centerLbl;
        UIElement.SetGridRow(centerBox, 1);
        UIElement.SetGridColumn(centerBox, 1);
        outerGrid.AddChild(centerBox);

        TextBox mRight = this.MakeMiniBoxSideInput(elemId, "Margin", curMargin, 2);
        UIElement.SetGridRow(mRight, 1);
        UIElement.SetGridColumn(mRight, 2);
        outerGrid.AddChild(mRight);

        TextBox mBottom = this.MakeMiniBoxSideInput(elemId, "Margin", curMargin, 3);
        UIElement.SetGridRow(mBottom, 2);
        UIElement.SetGridColumn(mBottom, 1);
        outerGrid.AddChild(mBottom);

        outerBox.Child = outerGrid;
        layoutStack.AddChild(outerBox);

        // Clean 4-Column PADDING Strip (L / T / R / B)
        var padRow = new Grid();
        padRow.SetColumnDefinitions("54,*,*,*,*,16");
        padRow.ColumnSpacing = 3.0f;
        var padLbl = new TextBlock("Padding");
        padLbl.FontSize = 10.0f;
        int padSrc = this.FindStagedXamlPropSource("Padding");
        padLbl.FontWeight = padSrc != 0 ? "Bold" : "Normal";
        this.BindThemeForeground(padLbl, padSrc != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        padLbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(padLbl, 0);
        padRow.AddChild(padLbl);
        for (int psi = 0; psi < 4; psi += 1) {
            TextBox pIn = this.MakeMiniBoxSideInput(elemId, "Padding", curPadding, psi);
            pIn.Width = 42.0f;
            pIn.HorizontalAlignment = HorizontalAlignment.Stretch;
            UIElement.SetGridColumn(pIn, psi + 1);
            padRow.AddChild(pIn);
        }
        Button padPeg = this.BuildPropertyPegButton(elemId, "Padding", padSrc, curPadding);
        UIElement.SetGridColumn(padPeg, 5);
        padRow.AddChild(padPeg);
        layoutStack.AddChild(padRow);

        // Compact Side-by-Side Width & Height
        layoutStack.AddChild(this.MakeCompactDualPropRow(elemId, "W", "Width", "Auto", "H", "Height", "Auto"));

        // Segmented Horizontal & Vertical Alignment Strips
        string[] hVals = new string[4];
        hVals[0] = "Left"; hVals[1] = "Center"; hVals[2] = "Right"; hVals[3] = "Stretch";
        string[] hShort = new string[4];
        hShort[0] = "Left"; hShort[1] = "Ctr"; hShort[2] = "Right"; hShort[3] = "Stretch";
        layoutStack.AddChild(this.MakeSegmentedEnumRow(elemId, "H-Align", "HorizontalAlignment", hVals, hShort, "Stretch"));

        string[] vVals = new string[4];
        vVals[0] = "Top"; vVals[1] = "Center"; vVals[2] = "Bottom"; vVals[3] = "Stretch";
        string[] vShort = new string[4];
        vShort[0] = "Top"; vShort[1] = "Ctr"; vShort[2] = "Btm"; vShort[3] = "Stretch";
        layoutStack.AddChild(this.MakeSegmentedEnumRow(elemId, "V-Align", "VerticalAlignment", vVals, vShort, "Stretch"));

        // Container-Contextual Properties
        if (this._xamlInspParentTag == "Grid") {
            layoutStack.AddChild(this.MakeCompactDualPropRow(elemId, "Row", "Grid.Row", "0", "Col", "Grid.Column", "0"));
            layoutStack.AddChild(this.MakeCompactDualPropRow(elemId, "RSp", "Grid.RowSpan", "1", "CSp", "Grid.ColumnSpan", "1"));
        } else if (this._xamlInspParentTag == "Canvas") {
            layoutStack.AddChild(this.MakeCompactDualPropRow(elemId, "Left", "Canvas.Left", "0", "Top", "Canvas.Top", "0"));
            layoutStack.AddChild(this.MakeBlendPropRow(elemId, "Panel.ZIndex", this.FindStagedXamlPropVal("Panel.ZIndex", ""), this.FindStagedXamlPropSource("Panel.ZIndex")));
        }
        if (safeTag == "StackPanel" || safeTag == "WrapPanel") {
            string[] oriVals = new string[2];
            oriVals[0] = "Vertical"; oriVals[1] = "Horizontal";
            string[] oriLbls = new string[2];
            oriLbls[0] = "Vertical"; oriLbls[1] = "Horizontal";
            layoutStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Orient", "Orientation", oriVals, oriLbls, "Vertical"));
            layoutStack.AddChild(this.MakeBlendPropRow(elemId, "Spacing", this.FindStagedXamlPropVal("Spacing", ""), this.FindStagedXamlPropSource("Spacing")));
        }

        layoutStack.AddChild(this.MakeCompactDualPropRow(elemId, "Rad", "CornerRadius", "0", "Bdr", "BorderThickness", "0"));

        layoutCard.Child = layoutStack;
        this._xamlPropsPanel.AddChild(layoutCard);

        // ====================================================================
        // Card 3: Typography & Content
        // ====================================================================
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle("Typography & Content"));
        var appCard = this.MakeCtxCardBorder();
        var appStack = new StackPanel();
        appStack.Orientation = Orientation.Vertical;
        appStack.Spacing = 4.0f;

        if (safeTag == "TextBlock" || safeTag == "TextBox") {
            appStack.AddChild(this.MakeBlendPropRow(elemId, "Text", this.FindStagedXamlPropVal("Text", ""), this.FindStagedXamlPropSource("Text")));
        } else if (safeTag == "Button" || safeTag == "CheckBox" || safeTag == "Label") {
            appStack.AddChild(this.MakeBlendPropRow(elemId, "Content", this.FindStagedXamlPropVal("Content", ""), this.FindStagedXamlPropSource("Content")));
        } else if (safeTag == "Image") {
            appStack.AddChild(this.MakeBlendPropRow(elemId, "Source", this.FindStagedXamlPropVal("Source", ""), this.FindStagedXamlPropSource("Source")));
        } else if (safeTag == "Slider" || safeTag == "ProgressBar") {
            appStack.AddChild(this.MakeBlendPropRow(elemId, "Value", this.FindStagedXamlPropVal("Value", ""), this.FindStagedXamlPropSource("Value")));
            appStack.AddChild(this.MakeCompactDualPropRow(elemId, "Min", "Minimum", "0", "Max", "Maximum", "100"));
        }

        // FontSize + Quick Size Chips
        string curFs = this.FindStagedXamlPropVal("FontSize", "");
        appStack.AddChild(this.MakeBlendPropRow(elemId, "FontSize", curFs, this.FindStagedXamlPropSource("FontSize")));
        var fsChips = new StackPanel();
        fsChips.Orientation = Orientation.Horizontal;
        fsChips.Spacing = 3.0f;
        var fsChipLbl = new TextBlock("Sizes:");
        fsChipLbl.FontSize = 9.5f;
        fsChipLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(fsChipLbl, "Theme.TextMuted");
        fsChips.AddChild(fsChipLbl);
        string[] fsPresets = new string[6];
        fsPresets[0] = "11"; fsPresets[1] = "12"; fsPresets[2] = "14"; fsPresets[3] = "16"; fsPresets[4] = "20"; fsPresets[5] = "28";
        for (int fsi = 0; fsi < 6; fsi += 1) {
            string capFs = fsPresets[fsi];
            var fb = this.MakeTinyButton(capFs, "Set FontSize = " + capFs, curFs == capFs ? "Theme.AccentSubtle" : "Theme.BgInput", curFs == capFs ? "Theme.AccentHover" : "Theme.TextSecondary", "");
            fb.Height = 18.0f;
            fb.FontSize = 9.5f;
            this.MarkButtonLocalChrome(fb);
            fb.Click += (object s, RoutedEventArgs e) => { self.CommitXamlAttrEdit(capId, "FontSize", capFs); };
            fsChips.AddChild(fb);
        }
        appStack.AddChild(fsChips);

        string[] fwVals = new string[3];
        fwVals[0] = "Normal"; fwVals[1] = "SemiBold"; fwVals[2] = "Bold";
        appStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Weight", "FontWeight", fwVals, fwVals, "Normal"));

        if (safeTag == "TextBlock" || safeTag == "TextBox") {
            string[] taVals = new string[3];
            taVals[0] = "Left"; taVals[1] = "Center"; taVals[2] = "Right";
            appStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Align", "TextAlignment", taVals, taVals, "Left"));

            string[] twVals = new string[2];
            twVals[0] = "NoWrap"; twVals[1] = "Wrap";
            appStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Wrap", "TextWrapping", twVals, twVals, "NoWrap"));
        }

        appCard.Child = appStack;
        this._xamlPropsPanel.AddChild(appCard);

        // ====================================================================
        // Card 4: Transform, Bindings & Custom Attribute Adder
        // ====================================================================
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle("Transform, Style & Custom"));
        var dataCard = this.MakeCtxCardBorder();
        var dataStack = new StackPanel();
        dataStack.Orientation = Orientation.Vertical;
        dataStack.Spacing = 4.0f;

        dataStack.AddChild(this.MakeBlendPropRow(elemId, "RenderTransform", this.FindStagedXamlPropVal("RenderTransform", ""), this.FindStagedXamlPropSource("RenderTransform")));
        dataStack.AddChild(this.MakeBlendPropRow(elemId, "Style", this.FindStagedXamlPropVal("Style", ""), this.FindStagedXamlPropSource("Style")));
        if (safeTag == "Button") {
            dataStack.AddChild(this.MakeBlendPropRow(elemId, "Command", this.FindStagedXamlPropVal("Command", ""), this.FindStagedXamlPropSource("Command")));
        }

        // Render any remaining explicit custom attributes not already shown above
        if (this._xamlPropNames != null) {
            for (int pi = 0; pi < this._xamlPropNames.Length; pi += 1) {
                if (!this._xamlPropExplicit[pi]) { continue; }
                string pn = this._xamlPropNames[pi];
                if (pn == "Background" || pn == "Foreground" || pn == "BorderBrush" ||
                    pn == "Margin" || pn == "Padding" || pn == "Width" || pn == "Height" ||
                    pn == "HorizontalAlignment" || pn == "VerticalAlignment" || pn == "CornerRadius" ||
                    pn == "Grid.Row" || pn == "Grid.Column" || pn == "Grid.RowSpan" || pn == "Grid.ColumnSpan" ||
                    pn == "Canvas.Left" || pn == "Canvas.Top" || pn == "Panel.ZIndex" ||
                    pn == "Orientation" || pn == "Spacing" || pn == "Text" || pn == "Content" || pn == "Source" ||
                    pn == "Value" || pn == "Minimum" || pn == "Maximum" ||
                    pn == "FontSize" || pn == "FontWeight" || pn == "TextAlignment" || pn == "TextWrapping" ||
                    pn == "Opacity" || pn == "BorderThickness" || pn == "Visibility" ||
                    pn == "RenderTransform" || pn == "x:Name" || pn == "Style" || pn == "Command") {
                    continue;
                }
                dataStack.AddChild(this.MakeBlendPropRow(elemId, pn, this._xamlPropVals[pi], this._xamlPropSourceKinds[pi]));
            }
        }

        // Inline "+ Set Attribute" Adder Row
        var addSep = new Border();
        addSep.Height = 1.0f;
        addSep.Margin = new Thickness(0.0f, 3.0f, 0.0f, 3.0f);
        this.BindThemeBackground(addSep, "Theme.BorderSubtle");
        dataStack.AddChild(addSep);

        var addRow = new Grid();
        addRow.SetColumnDefinitions("*,*,Auto");
        addRow.ColumnSpacing = 3.0f;
        TextBox customNameBox = this.MakeCompactXamlTextBox("", "Attribute", 10.0f);
        TextBox customValBox = this.MakeCompactXamlTextBox("", "Value", 10.0f);
        var btnAddAttr = this.MakeTinyButton("+ Set", "Add or Update Custom XAML Attribute", "Theme.AccentSubtle", "Theme.AccentHover", "");
        btnAddAttr.Height = 22.0f;
        this.MarkButtonLocalChrome(btnAddAttr);
        UIElement.SetGridColumn(customNameBox, 0);
        UIElement.SetGridColumn(customValBox, 1);
        UIElement.SetGridColumn(btnAddAttr, 2);
        btnAddAttr.Click += (object s, RoutedEventArgs e) => {
            string k = customNameBox.Text == null ? "" : customNameBox.Text.Trim();
            string v = customValBox.Text == null ? "" : customValBox.Text.Trim();
            if (k.Length > 0) {
                self.CommitXamlAttrEdit(capId, k, v);
            }
        };
        addRow.AddChild(customNameBox);
        addRow.AddChild(customValBox);
        addRow.AddChild(btnAddAttr);
        dataStack.AddChild(addRow);

        dataCard.Child = dataStack;
        this._xamlPropsPanel.AddChild(dataCard);
    }
}
