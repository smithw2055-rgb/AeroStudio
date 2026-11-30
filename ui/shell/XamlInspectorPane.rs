module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    // Blend-Grade XAML Inspector 2.0 State & Property Pegs
    public string _xamlInspTopMode = "Properties"; // Properties | Events
    public string _xamlInspBrushTarget = "Background";
    public string _xamlInspBrushMode = "Solid"; // None | Solid | Linear | Radial | Resource
    public string _xamlInspParentTag = "";
    public string _xamlInspFilterQuery = "";
    public string _xamlLastInspectedTag = "";
    public int _xamlLastInspectedLine1 = 1;
    public int _xamlLastBrushAutoElemId = -999;
    public TextBox _xamlInspFilterBox;

    // Sample Data (d:Data) State (_xamlSampleDataOn lives in CodeAndXamlPane.rs)
    public string _xamlSampleDatasetName = "";
    public int _xamlSampleFieldCount = 0;
    public Button _btnXamlSampleDataChip;
    public TextBlock _xamlSampleDatasetBadge;

    // Explicit DOM Attributes on Selected Element
    public string[] _xamlPropNames;
    public string[] _xamlPropVals;
    public bool[] _xamlPropExplicit;
    public int[] _xamlPropSourceKinds; // 0=Default, 1=Local, 2=Resource, 3=Binding, 4=TemplateBinding, 5=Animated

    // Schema-Driven Properties + Multi-Select Mixed State
    public string[] _xamlSchemaPropNames;
    public string[] _xamlSchemaPropKinds;
    public string[] _xamlSchemaEnumCsvs;
    public string[] _xamlSchemaCurVals;
    public int[] _xamlSchemaSourceKinds;
    public bool[] _xamlSchemaIsMixed;

    // Multi-Stop Gradient Brush Editor State
    public float[] _xamlGradStopOffsets;
    public string[] _xamlGradStopColors;
    public int _xamlGradSelectedStop = 0;
    public float _xamlGradAngleDeg = 90.0f;
    public bool _xamlGradStopDragging = false;
    public CustomDrawElement _xamlGradPreviewBar;
    public ColorPicker _xamlGradStopColorPicker;
    public NumericScrubber _xamlGradStopOffsetScrubber;
    public bool _suppressGradStopSync = false;

    // MVVM Data Binding Builder Popup State
    public Popup XamlBindingBuilderPopup;
    public int _xamlBindTargetElemId = -1;
    public string _xamlBindTargetProp = "";
    public string _xamlBindMode = "OneWay";
    public string[] _xamlBindVmClasses;
    public string[] _xamlBindMemberNames;
    public string[] _xamlBindMemberKinds;
    public string[] _xamlBindValueTypes;
    public TextBox _xamlBindFilterBox;
    public TextBox _xamlBindPathBox;
    public TextBox _xamlBindFallbackBox;
    public TextBox _xamlBindFormatBox;
    public StackPanel _xamlBindCandidatesPanel;
    public Button _btnBindModeOneWay;
    public Button _btnBindModeTwoWay;
    public Button _btnBindModeOneTime;

    // Routed Events Tab State
    public string[] _xamlEventNames;
    public string[] _xamlEventHandlers;
    public int[] _xamlEventLines;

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

    public void InitXamlInspectorFields() {
        this._xamlInspTopMode = "Properties";
        this._xamlInspBrushTarget = "Background";
        this._xamlInspBrushMode = "Solid";
        this._xamlInspParentTag = "";
        this._xamlInspFilterQuery = "";
        this._xamlLastInspectedTag = "";
        this._xamlLastInspectedLine1 = 1;
        this._xamlLastBrushAutoElemId = -999;
        this._xamlSampleDatasetName = "";
        this._xamlSampleFieldCount = 0;

        this._xamlPropNames = new string[0];
        this._xamlPropVals = new string[0];
        this._xamlPropExplicit = new bool[0];
        this._xamlPropSourceKinds = new int[0];

        this._xamlSchemaPropNames = new string[0];
        this._xamlSchemaPropKinds = new string[0];
        this._xamlSchemaEnumCsvs = new string[0];
        this._xamlSchemaCurVals = new string[0];
        this._xamlSchemaSourceKinds = new int[0];
        this._xamlSchemaIsMixed = new bool[0];

        this._xamlGradStopOffsets = new float[0];
        this._xamlGradStopOffsets.Push(0.0f);
        this._xamlGradStopOffsets.Push(1.0f);
        this._xamlGradStopColors = new string[0];
        this._xamlGradStopColors.Push("#FF2563EB");
        this._xamlGradStopColors.Push("#FF06B6D4");
        this._xamlGradSelectedStop = 0;
        this._xamlGradAngleDeg = 90.0f;
        this._xamlGradStopDragging = false;
        this._suppressGradStopSync = false;

        this._xamlBindTargetElemId = -1;
        this._xamlBindTargetProp = "";
        this._xamlBindMode = "OneWay";
        this._xamlBindVmClasses = new string[0];
        this._xamlBindMemberNames = new string[0];
        this._xamlBindMemberKinds = new string[0];
        this._xamlBindValueTypes = new string[0];

        this._xamlEventNames = new string[0];
        this._xamlEventHandlers = new string[0];
        this._xamlEventLines = new int[0];

        this._xamlHasMarginAnchors = false;
        this._xamlAnchorLeft = true;
        this._xamlAnchorTop = true;
        this._xamlAnchorRight = false;
        this._xamlAnchorBottom = false;
        this._xamlAnchorDistL = 0.0f;
        this._xamlAnchorDistT = 0.0f;
        this._xamlAnchorDistR = 0.0f;
        this._xamlAnchorDistB = 0.0f;
        this._xamlAnchorRefX = 0.0f;
        this._xamlAnchorRefY = 0.0f;
        this._xamlAnchorRefW = 0.0f;
        this._xamlAnchorRefH = 0.0f;
    }

    public void EnsureDefaultGradientStops() {
        if (this._xamlGradStopOffsets == null || this._xamlGradStopColors == null ||
            this._xamlGradStopOffsets.Length < 2 || this._xamlGradStopColors.Length < 2) {
            this._xamlGradStopOffsets = new float[0];
            this._xamlGradStopOffsets.Push(0.0f);
            this._xamlGradStopOffsets.Push(1.0f);
            this._xamlGradStopColors = new string[0];
            this._xamlGradStopColors.Push("#FF2563EB");
            this._xamlGradStopColors.Push("#FF06B6D4");
            this._xamlGradSelectedStop = 0;
            this._xamlGradAngleDeg = 90.0f;
        }
    }

    // ========================================================================
    // Host Sync Entrypoints for Inspector 2.0
    // ========================================================================
    public void HostSetXamlParentContainerTag(string parentTag) {
        this._xamlInspParentTag = parentTag == null ? "" : parentTag;
    }

    public void HostSetXamlSampleDataState(bool enabled, string activeDatasetName, int fieldCount) {
        this._xamlSampleDataOn = enabled;
        this._xamlSampleDatasetName = activeDatasetName == null ? "" : activeDatasetName;
        this._xamlSampleFieldCount = fieldCount >= 0 ? fieldCount : 0;
        this.RefreshXamlSampleDataBadgeVisuals();
    }

    public void RefreshXamlSampleDataBadgeVisuals() {
        if (this._btnXamlSampleDataChip != null) {
            this._btnXamlSampleDataChip.SetContent(this._xamlSampleDataOn ? "d:Data ON" : "d:Data OFF");
            this.BindThemeBackground(this._btnXamlSampleDataChip, this._xamlSampleDataOn ? "Theme.Success" : "Theme.BgInput");
            this.BindThemeForeground(this._btnXamlSampleDataChip, this._xamlSampleDataOn ? "Theme.TextOnAccent" : "Theme.TextMuted");
        }
        if (this._xamlSampleDatasetBadge != null) {
            if (this._xamlSampleDatasetName != null && this._xamlSampleDatasetName.Length > 0) {
                this._xamlSampleDatasetBadge.Text = this._xamlSampleDatasetName + " (" + EditorMath.IntToStr(this._xamlSampleFieldCount) + ")";
                this._xamlSampleDatasetBadge.Visibility = Visibility.Visible;
            } else {
                this._xamlSampleDatasetBadge.Text = "";
                this._xamlSampleDatasetBadge.Visibility = Visibility.Collapsed;
            }
        }
    }

    public void HostClearXamlSchemaProps() {
        this._xamlSchemaPropNames = new string[0];
        this._xamlSchemaPropKinds = new string[0];
        this._xamlSchemaEnumCsvs = new string[0];
        this._xamlSchemaCurVals = new string[0];
        this._xamlSchemaSourceKinds = new int[0];
        this._xamlSchemaIsMixed = new bool[0];
    }

    public void HostAddXamlSchemaProp(
        string propName, string propKind, string enumCsv, string curVal, int sourceKind, bool isMixed) {
        if (this._xamlSchemaPropNames == null) {
            this.HostClearXamlSchemaProps();
        }
        this._xamlSchemaPropNames.Push(propName == null ? "" : propName);
        this._xamlSchemaPropKinds.Push((propKind == null || propKind.Length == 0) ? "String" : propKind);
        this._xamlSchemaEnumCsvs.Push(enumCsv == null ? "" : enumCsv);
        this._xamlSchemaCurVals.Push(curVal == null ? "" : curVal);
        this._xamlSchemaSourceKinds.Push(sourceKind);
        this._xamlSchemaIsMixed.Push(isMixed);
    }

    public void HostClearXamlBindingCandidates() {
        this._xamlBindVmClasses = new string[0];
        this._xamlBindMemberNames = new string[0];
        this._xamlBindMemberKinds = new string[0];
        this._xamlBindValueTypes = new string[0];
    }

    public void HostAddXamlBindingCandidate(
        string vmClassName, string memberName, string memberKind, string valueTypeName) {
        if (this._xamlBindVmClasses == null) {
            this.HostClearXamlBindingCandidates();
        }
        this._xamlBindVmClasses.Push(vmClassName == null ? "ViewModel" : vmClassName);
        this._xamlBindMemberNames.Push(memberName == null ? "" : memberName);
        this._xamlBindMemberKinds.Push((memberKind == null || memberKind.Length == 0) ? "Property" : memberKind);
        this._xamlBindValueTypes.Push((valueTypeName == null || valueTypeName.Length == 0) ? "object" : valueTypeName);
    }

    public void HostClearXamlEvents() {
        this._xamlEventNames = new string[0];
        this._xamlEventHandlers = new string[0];
        this._xamlEventLines = new int[0];
    }

    public void HostAddXamlEventRow(string eventName, string currentHandler, int scriptLine1) {
        if (this._xamlEventNames == null) {
            this.HostClearXamlEvents();
        }
        this._xamlEventNames.Push(eventName == null ? "" : eventName);
        this._xamlEventHandlers.Push(currentHandler == null ? "" : currentHandler);
        this._xamlEventLines.Push(scriptLine1);
    }

    public void HostSetXamlActiveGradientState(string propName, bool isRadial, float angleDeg, string stopsSpec) {
        if (propName != null && propName.Length > 0 && propName == this._xamlInspBrushTarget) {
            this._xamlInspBrushMode = isRadial ? "Radial" : "Linear";
        }
        this._xamlGradAngleDeg = angleDeg;
        if (stopsSpec != null && stopsSpec.Length > 0) {
            var offs = new float[0];
            var cols = new string[0];
            string[] items = stopsSpec.Split(";");
            for (int i = 0; i < items.Length; i += 1) {
                string it = items[i].Trim();
                int ci = it.IndexOf(":");
                if (ci > 0 && ci + 1 < it.Length) {
                    float o = Math.Clampf(ParseUtil.ParseFloat(it.Substring(0, ci).Trim(), 0.0f), 0.0f, 1.0f);
                    string c = it.Substring(ci + 1).Trim();
                    offs.Push(o);
                    cols.Push(c);
                }
            }
            if (offs.Length >= 2) {
                this._xamlGradStopOffsets = offs;
                this._xamlGradStopColors = cols;
                this._xamlGradSelectedStop = EditorMath.Clampi(this._xamlGradSelectedStop, 0, offs.Length - 1);
            }
        }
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
        if (this._xamlPropNames != null) {
            for (int i = 0; i < this._xamlPropNames.Length; i += 1) {
                if (this._xamlPropNames[i] == propName) {
                    return this._xamlPropVals[i] == null ? fallback : this._xamlPropVals[i];
                }
            }
        }
        if (this._xamlSchemaPropNames != null) {
            for (int si = 0; si < this._xamlSchemaPropNames.Length; si += 1) {
                if (this._xamlSchemaPropNames[si] == propName && this._xamlSchemaCurVals[si] != null && this._xamlSchemaCurVals[si].Length > 0) {
                    return this._xamlSchemaCurVals[si];
                }
            }
        }
        return fallback;
    }

    public int FindStagedXamlPropSource(string propName) {
        if (this._xamlPropNames != null) {
            for (int i = 0; i < this._xamlPropNames.Length; i += 1) {
                if (this._xamlPropNames[i] == propName) {
                    return this._xamlPropSourceKinds[i];
                }
            }
        }
        if (this._xamlSchemaPropNames != null) {
            for (int si = 0; si < this._xamlSchemaPropNames.Length; si += 1) {
                if (this._xamlSchemaPropNames[si] == propName) {
                    return this._xamlSchemaSourceKinds[si];
                }
            }
        }
        return 0;
    }

    public bool IsXamlPropMixed(string propName) {
        if (this._xamlSchemaPropNames != null) {
            for (int si = 0; si < this._xamlSchemaPropNames.Length; si += 1) {
                if (this._xamlSchemaPropNames[si] == propName) {
                    return this._xamlSchemaIsMixed[si];
                }
            }
        }
        string raw = this.FindStagedXamlPropVal(propName, "");
        return raw == "—" || raw == "<mixed>";
    }

    public int HostGetXamlPropertyPegKind(string propName) {
        return this.FindStagedXamlPropSource(propName == null ? "" : propName);
    }

    // ========================================================================
    // VSM Red-Frame-Aware Attribute & Gradient Mutation Routing
    // ========================================================================
    public string BuildVsmRecordingExtraPayload() {
        if (!this._xamlVsmRecording) { return ""; }
        string grp = (this._xamlActiveVsmGroup != null && this._xamlActiveVsmGroup.Length > 0)
            ? this._xamlActiveVsmGroup
            : "CommonStates";
        string st = (this._xamlActiveVsmState != null && this._xamlActiveVsmState.Length > 0)
            ? this._xamlActiveVsmState
            : "Normal";
        string tr = (this._xamlVsmTransitionSec != null && this._xamlVsmTransitionSec.Length > 0)
            ? this._xamlVsmTransitionSec
            : "0.25s";
        return this.EncodePayloadPair("extra.vsmRecording", "1") +
               this.EncodePayloadPair("extra.vsmGroup", grp) +
               this.EncodePayloadPair("extra.vsmState", st) +
               this.EncodePayloadPair("extra.vsmTransitionSec", tr);
    }

    public void CommitXamlAttrEdit(int elemId, string attrName, string nextVal) {
        string enc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(elemId)) +
                     this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(elemId)) +
                     this.EncodePayloadPair("propPath", attrName) +
                     this.EncodePayloadPair("textPayload", nextVal == null ? "" : nextVal) +
                     this.BuildVsmRecordingExtraPayload();
        this.DispatchCommand("xaml_set_attr", enc);
    }

    public void RemoveXamlAttrEdit(int elemId, string attrName) {
        string enc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(elemId)) +
                     this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(elemId)) +
                     this.EncodePayloadPair("propPath", attrName);
        this.DispatchCommand("xaml_remove_attr", enc);
    }

    public void PreviewLiveAttrOnArtboard(string propName, float val, string colorHex) {
        if (this.XamlLiveCanvasHost == null || this.XamlLiveCanvasHost.Child == null) { return; }
        UIElement rootEl = this.XamlLiveCanvasHost.Child;
        UIElement target = rootEl;
        string selNm = this.GetSelectedXamlElementName();
        if (selNm.Length > 0) {
            UIElement found = rootEl.FindName(selNm);
            if (found != null) { target = found; }
        }
        if (target == null) { return; }

        if (colorHex != null && colorHex.Length > 0) {
            SolidColorBrush br = new SolidColorBrush(colorHex);
            if (propName == "Background") { target.Background = br; }
            else if (propName == "Foreground") {
                if (target is Control) { (target as Control).Foreground = br; }
                else if (target is TextBlock) { (target as TextBlock).Foreground = br; }
            } else if (propName == "BorderBrush") {
                if (target is Border) { (target as Border).BorderBrush = br; }
                else if (target is Control) { (target as Control).BorderBrush = br; }
            }
            return;
        }

        if (propName == "Opacity") { target.Opacity = Math.Clampf(val, 0.0f, 1.0f); }
        else if (propName == "Width" && val >= 0.0f) { target.Width = val; }
        else if (propName == "Height" && val >= 0.0f) { target.Height = val; }
        else if (propName == "MinWidth" && val >= 0.0f) { target.MinWidth = val; }
        else if (propName == "MaxWidth" && val > 0.0f) { target.MaxWidth = val; }
        else if (propName == "FontSize" && val >= 6.0f) {
            if (target is Control) { (target as Control).FontSize = val; }
            else if (target is TextBlock) { (target as TextBlock).FontSize = val; }
        }
    }

    public void ApplyHexToColorPicker(ColorPicker cp, string hexOrEmpty, string fallbackHex) {
        if (cp == null) { return; }
        string src = (hexOrEmpty != null && hexOrEmpty.StartsWith("#")) ? hexOrEmpty : fallbackHex;
        uint defPacked = ParseUtil.PackArgb(255u, 37u, 99u, 235u);
        uint parsed = ParseUtil.ParseHexColor(src, defPacked);
        if (src == "#00000000" || src == "#0000") {
            cp.SetColor(0.0f, 0.0f, 0.0f, 0.0f, false);
            return;
        }
        float a = (float)((parsed / 16777216u) % 256u) / 255.0f;
        float b = (float)((parsed / 65536u) % 256u) / 255.0f;
        float g = (float)((parsed / 256u) % 256u) / 255.0f;
        float r = (float)(parsed % 256u) / 255.0f;
        cp.SetColor(r, g, b, a, false);
    }

    // ========================================================================
    // Property Peg Menu 2.0 & MVVM Binding Builder Popup
    // ========================================================================
    public void EnsureXamlBindingBuilderPopup() {
        if (this.XamlBindingBuilderPopup != null) { return; }
        var self = this;
        this.XamlBindingBuilderPopup = new Popup();
        this.XamlBindingBuilderPopup.Placement = "Left";
        this.XamlBindingBuilderPopup.StaysOpen = false;

        var card = new Border();
        card.Width = 286.0f;
        card.Padding = new Thickness(8.0f);
        card.CornerRadius = new CornerRadius(6.0f);
        card.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(card, "Theme.BgSurface");
        this.BindThemeBorder(card, "Theme.BorderStrong");

        var col = new StackPanel();
        col.Orientation = Orientation.Vertical;
        col.Spacing = 5.0f;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        var titleTb = new TextBlock("Create Data Binding");
        titleTb.FontSize = 11.0f;
        titleTb.FontWeight = "Bold";
        this.BindThemeForeground(titleTb, "Theme.AccentHover");
        titleTb.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(titleTb, 0);

        var btnClose = this.MakeTinyButton("×", "Close Binding Builder (Esc)", "Theme.BgInput", "Theme.TextMuted", "");
        btnClose.Width = 20.0f;
        btnClose.Height = 20.0f;
        this.MarkButtonLocalChrome(btnClose);
        btnClose.Click += (object s, RoutedEventArgs e) => {
            self.XamlBindingBuilderPopup.IsOpen = false;
        };
        UIElement.SetGridColumn(btnClose, 1);
        hdrRow.AddChild(titleTb);
        hdrRow.AddChild(btnClose);
        col.AddChild(hdrRow);

        this._xamlBindFilterBox = this.MakeCompactXamlTextBox("", "Filter [Observable] ViewModel properties & commands...", 10.0f);
        this._xamlBindFilterBox.TextChanged += (object s, TextChangedEventArgs e) => {
            self.RebuildXamlBindingCandidatesList();
        };
        this._xamlBindFilterBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Escape) {
                self.XamlBindingBuilderPopup.IsOpen = false;
                ke.Handled = true;
            }
        };
        col.AddChild(this._xamlBindFilterBox);

        var candScroll = new ScrollViewer();
        candScroll.MaxHeight = 148.0f;
        candScroll.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this._xamlBindCandidatesPanel = new StackPanel();
        this._xamlBindCandidatesPanel.Orientation = Orientation.Vertical;
        this._xamlBindCandidatesPanel.Spacing = 2.0f;
        candScroll.Content = this._xamlBindCandidatesPanel;
        col.AddChild(candScroll);

        // Path Row
        var pathRow = new Grid();
        pathRow.SetColumnDefinitions("66,*");
        pathRow.ColumnSpacing = 4.0f;
        var pathLbl = new TextBlock("Path");
        pathLbl.FontSize = 10.0f;
        pathLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(pathLbl, "Theme.TextSecondary");
        this._xamlBindPathBox = this.MakeCompactXamlTextBox("", "HealthRatio / BoostCommand", 10.0f);
        UIElement.SetGridColumn(pathLbl, 0);
        UIElement.SetGridColumn(this._xamlBindPathBox, 1);
        pathRow.AddChild(pathLbl);
        pathRow.AddChild(this._xamlBindPathBox);
        col.AddChild(pathRow);

        // Mode Row: OneWay | TwoWay | OneTime
        var modeRow = new Grid();
        modeRow.SetColumnDefinitions("66,*,*,*");
        modeRow.ColumnSpacing = 3.0f;
        var modeLbl = new TextBlock("Mode");
        modeLbl.FontSize = 10.0f;
        modeLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(modeLbl, "Theme.TextSecondary");
        UIElement.SetGridColumn(modeLbl, 0);

        this._btnBindModeOneWay = this.MakeTinyButton("OneWay", "Mode=OneWay", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnBindModeTwoWay = this.MakeTinyButton("TwoWay", "Mode=TwoWay", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnBindModeOneTime = this.MakeTinyButton("OneTime", "Mode=OneTime", "Theme.BgInput", "Theme.TextSecondary", "");
        this.MarkButtonLocalChrome(this._btnBindModeOneWay);
        this.MarkButtonLocalChrome(this._btnBindModeTwoWay);
        this.MarkButtonLocalChrome(this._btnBindModeOneTime);
        UIElement.SetGridColumn(this._btnBindModeOneWay, 1);
        UIElement.SetGridColumn(this._btnBindModeTwoWay, 2);
        UIElement.SetGridColumn(this._btnBindModeOneTime, 3);
        this._btnBindModeOneWay.Click += (object s, RoutedEventArgs e) => { self.SelectXamlBindMode("OneWay"); };
        this._btnBindModeTwoWay.Click += (object s, RoutedEventArgs e) => { self.SelectXamlBindMode("TwoWay"); };
        this._btnBindModeOneTime.Click += (object s, RoutedEventArgs e) => { self.SelectXamlBindMode("OneTime"); };
        modeRow.AddChild(modeLbl);
        modeRow.AddChild(this._btnBindModeOneWay);
        modeRow.AddChild(this._btnBindModeTwoWay);
        modeRow.AddChild(this._btnBindModeOneTime);
        col.AddChild(modeRow);

        // FallbackValue Row
        var fbRow = new Grid();
        fbRow.SetColumnDefinitions("66,*");
        fbRow.ColumnSpacing = 4.0f;
        var fbLbl = new TextBlock("Fallback");
        fbLbl.FontSize = 10.0f;
        fbLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(fbLbl, "Theme.TextMuted");
        this._xamlBindFallbackBox = this.MakeCompactXamlTextBox("", "Optional FallbackValue", 10.0f);
        UIElement.SetGridColumn(fbLbl, 0);
        UIElement.SetGridColumn(this._xamlBindFallbackBox, 1);
        fbRow.AddChild(fbLbl);
        fbRow.AddChild(this._xamlBindFallbackBox);
        col.AddChild(fbRow);

        // StringFormat Row
        var fmtRow = new Grid();
        fmtRow.SetColumnDefinitions("66,*");
        fmtRow.ColumnSpacing = 4.0f;
        var fmtLbl = new TextBlock("Format");
        fmtLbl.FontSize = 10.0f;
        fmtLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(fmtLbl, "Theme.TextMuted");
        this._xamlBindFormatBox = this.MakeCompactXamlTextBox("", "Optional {0:F0}%", 10.0f);
        UIElement.SetGridColumn(fmtLbl, 0);
        UIElement.SetGridColumn(this._xamlBindFormatBox, 1);
        fmtRow.AddChild(fmtLbl);
        fmtRow.AddChild(this._xamlBindFormatBox);
        col.AddChild(fmtRow);

        var btnApply = this.MakeTinyButton("Apply Binding", "Write {Binding ...} Markup Extension to XAML DOM", "Theme.Accent", "Theme.TextOnAccent", "");
        btnApply.Height = 24.0f;
        this.MarkButtonLocalChrome(btnApply);
        btnApply.Click += (object s, RoutedEventArgs e) => {
            string path = self._xamlBindPathBox != null && self._xamlBindPathBox.Text != null ? self._xamlBindPathBox.Text.Trim() : "";
            if (path.Length == 0) { return; }
            string fb = self._xamlBindFallbackBox != null && self._xamlBindFallbackBox.Text != null ? self._xamlBindFallbackBox.Text.Trim() : "";
            string sf = self._xamlBindFormatBox != null && self._xamlBindFormatBox.Text != null ? self._xamlBindFormatBox.Text.Trim() : "";
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlBindTargetElemId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlBindTargetElemId)) +
                         self.EncodePayloadPair("propPath", self._xamlBindTargetProp) +
                         self.EncodePayloadPair("textPayload", path) +
                         self.EncodePayloadPair("extra.path", path) +
                         self.EncodePayloadPair("extra.mode", self._xamlBindMode) +
                         self.EncodePayloadPair("extra.fallbackValue", fb) +
                         self.EncodePayloadPair("extra.stringFormat", sf);
            self.DispatchCommand("xaml_apply_binding", enc);
            self.XamlBindingBuilderPopup.IsOpen = false;
        };
        col.AddChild(btnApply);

        card.Child = col;
        this.XamlBindingBuilderPopup.Child = card;
    }

    public void SelectXamlBindMode(string mode) {
        this._xamlBindMode = (mode == null || mode.Length == 0) ? "OneWay" : mode;
        bool m1 = (this._xamlBindMode == "OneWay");
        bool m2 = (this._xamlBindMode == "TwoWay");
        bool m3 = (this._xamlBindMode == "OneTime");
        if (this._btnBindModeOneWay != null) {
            this.BindThemeBackground(this._btnBindModeOneWay, m1 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnBindModeOneWay, m1 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnBindModeTwoWay != null) {
            this.BindThemeBackground(this._btnBindModeTwoWay, m2 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnBindModeTwoWay, m2 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnBindModeOneTime != null) {
            this.BindThemeBackground(this._btnBindModeOneTime, m3 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnBindModeOneTime, m3 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
    }

    public void RebuildXamlBindingCandidatesList() {
        if (this._xamlBindCandidatesPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._xamlBindCandidatesPanel);
        var self = this;
        string flt = (this._xamlBindFilterBox != null && this._xamlBindFilterBox.Text != null)
            ? this._xamlBindFilterBox.Text.Trim().ToLower()
            : "";

        int total = this._xamlBindMemberNames != null ? this._xamlBindMemberNames.Length : 0;
        int shown = 0;
        for (int i = 0; i < total; i += 1) {
            string vmCls = this._xamlBindVmClasses[i];
            string mName = this._xamlBindMemberNames[i];
            string mKind = this._xamlBindMemberKinds[i];
            string vType = this._xamlBindValueTypes[i];
            if (flt.Length > 0) {
                string hay = (vmCls + "." + mName + " " + vType).ToLower();
                if (!hay.Contains(flt)) { continue; }
            }
            string capMember = mName;
            bool isCmd = (mKind == "Command" || mKind == "RelayCommand" || vType.Contains("Command"));

            var itemBtn = new Button();
            itemBtn.SetContent((isCmd ? "[Cmd] " : "[Prop] ") + vmCls + "." + mName + " : " + vType);
            itemBtn.Height = 22.0f;
            itemBtn.FontSize = 10.0f;
            itemBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
            itemBtn.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
            itemBtn.CornerRadius = new CornerRadius(3.0f);
            itemBtn.BorderThickness = new Thickness(1.0f);
            this.BindThemeBackground(itemBtn, "Theme.BgInput");
            this.BindThemeBorder(itemBtn, "Theme.BorderSubtle");
            this.BindThemeForeground(itemBtn, isCmd ? "Theme.Warning" : "Theme.TextPrimary");
            this.MarkButtonLocalChrome(itemBtn);
            itemBtn.Click += (object s, RoutedEventArgs e) => {
                if (self._xamlBindPathBox != null) {
                    self._xamlBindPathBox.Text = capMember;
                }
            };
            this._xamlBindCandidatesPanel.AddChild(itemBtn);
            shown += 1;
        }
        if (shown == 0) {
            var hint = new TextBlock(total == 0
                ? "No reflected ViewModel symbols cached yet — enter any Binding Path below."
                : "No ViewModel members match filter.");
            hint.FontSize = 9.8f;
            hint.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(hint, "Theme.TextMuted");
            this._xamlBindCandidatesPanel.AddChild(hint);
        }
    }

    public void OpenXamlBindingBuilderPopup(UIElement anchor, int elemId, string attrName, string curVal) {
        this.EnsureXamlBindingBuilderPopup();
        this._xamlBindTargetElemId = elemId;
        this._xamlBindTargetProp = attrName == null ? "" : attrName;

        string initPath = this._xamlBindTargetProp;
        string initMode = (attrName == "Text" || attrName == "Value" || attrName == "IsChecked" || attrName == "SelectedItem")
            ? "TwoWay"
            : "OneWay";
        string initFb = "";
        string initFmt = "";

        if (curVal != null && curVal.StartsWith("{Binding")) {
            string inner = curVal.Substring(8);
            if (inner.EndsWith("}")) { inner = inner.Substring(0, inner.Length - 1); }
            string[] clauses = inner.Split(",");
            for (int ci = 0; ci < clauses.Length; ci += 1) {
                string cl = clauses[ci].Trim();
                if (cl.StartsWith("Path=")) { initPath = cl.Substring(5).Trim(); }
                else if (cl.StartsWith("Mode=")) { initMode = cl.Substring(5).Trim(); }
                else if (cl.StartsWith("FallbackValue=")) { initFb = cl.Substring(14).Trim(); }
                else if (cl.StartsWith("StringFormat=")) { initFmt = cl.Substring(13).Trim(); }
                else if (ci == 0 && cl.Length > 0 && cl.IndexOf("=") < 0) { initPath = cl; }
            }
        }

        if (this._xamlBindPathBox != null) { this._xamlBindPathBox.Text = initPath; }
        if (this._xamlBindFallbackBox != null) { this._xamlBindFallbackBox.Text = initFb; }
        if (this._xamlBindFormatBox != null) { this._xamlBindFormatBox.Text = initFmt; }
        if (this._xamlBindFilterBox != null) { this._xamlBindFilterBox.Text = ""; }
        this.SelectXamlBindMode(initMode);
        this.RebuildXamlBindingCandidatesList();

        this.XamlBindingBuilderPopup.PlacementTarget = anchor != null ? anchor : this._xamlCtxPanel;
        this.XamlBindingBuilderPopup.IsOpen = true;
        if (this._xamlBindPathBox != null) {
            this._xamlBindPathBox.Focus();
        }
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

        string tip = attrName + " — Default / Inherited (Click for Property Peg Menu)";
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

        var miReset = new MenuItem("Reset to Default");
        miReset.Click += (object s, RoutedEventArgs e) => {
            self.RemoveXamlAttrEdit(capId, capAttr);
        };
        cm.AddItem(miReset);

        var miBind = new MenuItem("Create Data Binding...");
        miBind.Click += (object s, RoutedEventArgs e) => {
            self.OpenXamlBindingBuilderPopup(pegBtn, capId, capAttr, capVal);
        };
        cm.AddItem(miBind);

        var miTplBind = new MenuItem("TemplateBinding {" + capAttr + "}");
        miTplBind.Click += (object s, RoutedEventArgs e) => {
            self.CommitXamlAttrEdit(capId, capAttr, "{TemplateBinding " + capAttr + "}");
        };
        cm.AddItem(miTplBind);

        cm.AddItem(new Separator());

        var miExtRes = new MenuItem("Extract Value to Resource...");
        miExtRes.Click += (object s, RoutedEventArgs e) => {
            string baseNm = self.GetSelectedXamlElementName();
            if (baseNm.Length == 0) { baseNm = self._xamlLastInspectedTag.Length > 0 ? self._xamlLastInspectedTag : "Elem"; }
            string resKey = baseNm + "_" + capAttr.Replace(".", "_");
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("propPath", capAttr) +
                         self.EncodePayloadPair("textPayload", resKey) +
                         self.EncodePayloadPair("extra.currentValue", capVal) +
                         self.EncodePayloadPair("extra.useDynamic", "1");
            self.DispatchCommand("xaml_extract_resource", enc);
        };
        cm.AddItem(miExtRes);

        var miExtStyle = new MenuItem("Extract Element to Style...");
        miExtStyle.Click += (object s, RoutedEventArgs e) => {
            string baseNm = self.GetSelectedXamlElementName();
            if (baseNm.Length == 0) { baseNm = self._xamlLastInspectedTag.Length > 0 ? self._xamlLastInspectedTag : "Elem"; }
            string styleKey = baseNm + "Style";
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("textPayload", styleKey);
            self.DispatchCommand("xaml_extract_style", enc);
        };
        cm.AddItem(miExtStyle);

        var miEditTpl = new MenuItem("Edit Template → Edit a Copy...");
        miEditTpl.Click += (object s, RoutedEventArgs e) => {
            string tplKey = (self._xamlLastInspectedTag.Length > 0 ? self._xamlLastInspectedTag : "Control") + "TemplateStyle";
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("textPayload", tplKey);
            self.DispatchCommand("xaml_edit_template_copy", enc);
        };
        cm.AddItem(miEditTpl);

        cm.AddItem(new Separator());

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

    // ========================================================================
    // Row Builders: TextBox, NumericScrubber, Dual Scrubber, Enum, Thickness
    // ========================================================================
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

    public string FormatScrubberAttrValue(float v, int decimals) {
        if (decimals <= 0) {
            return EditorMath.IntToStr(EditorMath.RoundToInt(v));
        }
        if (decimals == 1) {
            int tenths = EditorMath.RoundToInt(v * 10.0f);
            if (tenths % 10 == 0) {
                return EditorMath.IntToStr(tenths / 10);
            }
            bool neg = tenths < 0;
            int absT = neg ? -tenths : tenths;
            return (neg ? "-" : "") + EditorMath.IntToStr(absT / 10) + "." + EditorMath.IntToStr(absT % 10);
        }
        return this.FormatFixed2(v);
    }

    public Grid MakeBlendPropRow(int elemId, string attrName, string curVal, int sourceKind) {
        var self = this;
        int capId = elemId;
        string capAttr = attrName;
        bool mixed = this.IsXamlPropMixed(attrName);
        string origVal = mixed ? "" : (curVal == null ? "" : curVal);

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

        TextBox box = this.MakeCompactXamlTextBox(origVal, mixed ? "— (Mixed)" : "Auto / Default", 10.5f);
        UIElement.SetGridColumn(box, 1);
        box.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                string nv = box.Text == null ? "" : box.Text.Trim();
                if (nv.Length == 0 && origVal.Length > 0) {
                    self.RemoveXamlAttrEdit(capId, capAttr);
                } else if (nv.Length > 0 || !mixed) {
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
                } else if (v.Trim().Length > 0) {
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

    public Grid MakeXamlScrubberRow(
        int elemId, string labelTxt, string propName, string badgeGlyph,
        float defaultVal, float minV, float maxV, float stepV, int decimals, bool allowAutoReset) {
        string curVal = this.FindStagedXamlPropVal(propName, "");
        int srcKind = this.FindStagedXamlPropSource(propName);
        if (curVal.StartsWith("{")) {
            return this.MakeBlendPropRow(elemId, propName, curVal, srcKind);
        }

        var self = this;
        int capId = elemId;
        string capProp = propName;
        int capDec = decimals;
        bool mixed = this.IsXamlPropMixed(propName);
        bool isAuto = !mixed && (curVal.Length == 0 || curVal == "Auto" || curVal == "NaN");

        var row = new Grid();
        row.SetColumnDefinitions(allowAutoReset ? "82,*,34,16" : "82,*,16");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock(labelTxt);
        lbl.FontSize = 10.5f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        lbl.SetToolTip(propName);
        UIElement.SetGridColumn(lbl, 0);

        var sc = new NumericScrubber();
        sc.MinWidth = 56.0f;
        sc.Height = 23.0f;
        sc.Label = (badgeGlyph != null && badgeGlyph.Length > 0) ? badgeGlyph : labelTxt.Substring(0, 1);
        sc.Minimum = minV;
        sc.Maximum = maxV;
        sc.Step = stepV;
        sc.Decimals = decimals;
        sc.PropertyPath = propName;
        sc.Value = isAuto ? defaultVal : ParseUtil.ParseFloat(curVal, defaultVal);
        sc.IsMixed = mixed;
        sc.ValueChanged += (object s, ValueEditLifecycleEventArgs ev) => {
            if (ev.Phase == EditLifecyclePhase.Change) {
                self.PreviewLiveAttrOnArtboard(capProp, ev.NewValue, "");
            }
        };
        sc.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
            self.CommitXamlAttrEdit(capId, capProp, self.FormatScrubberAttrValue(ev.NewValue, capDec));
        };
        UIElement.SetGridColumn(sc, 1);

        row.AddChild(lbl);
        row.AddChild(sc);

        if (allowAutoReset) {
            var btnAuto = this.MakeTinyButton("Auto", "Reset " + propName + " to Auto / Default",
                isAuto ? "Theme.AccentSubtle" : "Theme.BgInput",
                isAuto ? "Theme.AccentHover" : "Theme.TextMuted", "");
            btnAuto.Height = 22.0f;
            btnAuto.FontSize = 9.0f;
            this.MarkButtonLocalChrome(btnAuto);
            btnAuto.Click += (object s, RoutedEventArgs e) => {
                self.RemoveXamlAttrEdit(capId, capProp);
            };
            UIElement.SetGridColumn(btnAuto, 2);
            row.AddChild(btnAuto);
        }

        Button peg = this.BuildPropertyPegButton(elemId, propName, srcKind, curVal);
        UIElement.SetGridColumn(peg, allowAutoReset ? 3 : 2);
        row.AddChild(peg);
        return row;
    }

    public Grid MakeDualScrubberRow(
        int elemId,
        string lblA, string propA, float defA, float minA, float maxA, float stepA, int decA,
        string lblB, string propB, float defB, float minB, float maxB, float stepB, int decB,
        bool allowAutoBtn) {
        var self = this;
        int capId = elemId;
        var grid = new Grid();
        grid.SetColumnDefinitions("*,6,*");

        string[] props = new string[2]; props[0] = propA; props[1] = propB;
        string[] lbls = new string[2]; lbls[0] = lblA; lbls[1] = lblB;
        float[] defs = new float[2]; defs[0] = defA; defs[1] = defB;
        float[] mins = new float[2]; mins[0] = minA; mins[1] = minB;
        float[] maxs = new float[2]; maxs[0] = maxA; maxs[1] = maxB;
        float[] steps = new float[2]; steps[0] = stepA; steps[1] = stepB;
        int[] decs = new int[2]; decs[0] = decA; decs[1] = decB;

        for (int ci = 0; ci < 2; ci += 1) {
            string capP = props[ci];
            int capDec = decs[ci];
            string curV = this.FindStagedXamlPropVal(capP, "");
            int srcK = this.FindStagedXamlPropSource(capP);
            bool mixed = this.IsXamlPropMixed(capP);
            bool isAuto = !mixed && (curV.Length == 0 || curV == "Auto" || curV == "NaN");

            var sub = new Grid();
            sub.SetColumnDefinitions(allowAutoBtn ? "*,28,15" : "*,15");
            sub.ColumnSpacing = 2.0f;
            UIElement.SetGridColumn(sub, ci == 0 ? 0 : 2);

            if (curV.StartsWith("{")) {
                TextBox tb = this.MakeCompactXamlTextBox(curV, "Auto", 9.8f);
                UIElement.SetGridColumn(tb, 0);
                tb.KeyDown += (object s, KeyEventArgs ke) => {
                    if (ke.Key == KeyCode.Enter) {
                        string nv = tb.Text == null ? "" : tb.Text.Trim();
                        if (nv.Length == 0) { self.RemoveXamlAttrEdit(capId, capP); }
                        else { self.CommitXamlAttrEdit(capId, capP, nv); }
                        ke.Handled = true;
                    }
                };
                sub.AddChild(tb);
            } else {
                var sc = new NumericScrubber();
                sc.MinWidth = 48.0f;
                sc.Height = 23.0f;
                sc.Label = lbls[ci];
                sc.Minimum = mins[ci];
                sc.Maximum = maxs[ci];
                sc.Step = steps[ci];
                sc.Decimals = capDec;
                sc.PropertyPath = capP;
                sc.Value = isAuto ? defs[ci] : ParseUtil.ParseFloat(curV, defs[ci]);
                sc.IsMixed = mixed;
                sc.SetToolTip(capP + (isAuto ? " (Auto)" : ""));
                sc.ValueChanged += (object s, ValueEditLifecycleEventArgs ev) => {
                    if (ev.Phase == EditLifecyclePhase.Change) {
                        self.PreviewLiveAttrOnArtboard(capP, ev.NewValue, "");
                    }
                };
                sc.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                    self.CommitXamlAttrEdit(capId, capP, self.FormatScrubberAttrValue(ev.NewValue, capDec));
                };
                UIElement.SetGridColumn(sc, 0);
                sub.AddChild(sc);
            }

            if (allowAutoBtn) {
                var aBtn = this.MakeTinyButton("A", "Reset " + capP + " to Auto",
                    isAuto ? "Theme.AccentSubtle" : "Theme.BgInput",
                    isAuto ? "Theme.AccentHover" : "Theme.TextMuted", "");
                aBtn.Width = 24.0f;
                aBtn.Height = 22.0f;
                aBtn.FontSize = 9.0f;
                this.MarkButtonLocalChrome(aBtn);
                aBtn.Click += (object s, RoutedEventArgs e) => {
                    self.RemoveXamlAttrEdit(capId, capP);
                };
                UIElement.SetGridColumn(aBtn, 1);
                sub.AddChild(aBtn);
            }

            Button pg = this.BuildPropertyPegButton(elemId, capP, srcK, curV);
            UIElement.SetGridColumn(pg, allowAutoBtn ? 2 : 1);
            sub.AddChild(pg);
            grid.AddChild(sub);
        }
        return grid;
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
            bool mixed = this.IsXamlPropMixed(capP);
            string origV = mixed ? "" : (vals[ci] == null ? "" : vals[ci]);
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

            TextBox tb = this.MakeCompactXamlTextBox(origV, mixed ? "—" : phs[ci], 10.0f);
            UIElement.SetGridColumn(tb, 1);
            tb.KeyDown += (object s, KeyEventArgs ke) => {
                if (ke.Key == KeyCode.Enter) {
                    string nv = tb.Text == null ? "" : tb.Text.Trim();
                    if (nv.Length == 0 && !mixed) { self.RemoveXamlAttrEdit(capId, capP); }
                    else if (nv.Length > 0) { self.CommitXamlAttrEdit(capId, capP, nv); }
                    ke.Handled = true;
                }
            };
            tb.LostFocus += (object s, RoutedEventArgs re) => {
                string nv = tb.Text == null ? "" : tb.Text.Trim();
                if (nv != origV) {
                    if (nv.Length == 0 && !mixed) { self.RemoveXamlAttrEdit(capId, capP); }
                    else if (nv.Length > 0) { self.CommitXamlAttrEdit(capId, capP, nv); }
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
        bool mixed = this.IsXamlPropMixed(propName);
        string activeVal = mixed ? "" : (curVal.Length > 0 ? curVal : defaultFallback);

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
            bool isOn = !mixed && (activeVal == capV);
            bool isExplicitOn = !mixed && (curVal == capV);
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

    public Grid MakeDropdownEnumRow(int elemId, string propName, string enumCsv, string curVal, int srcKind, bool mixed) {
        var self = this;
        int capId = elemId;
        string capProp = propName;
        string[] opts = enumCsv.Split(",");
        var cleanOpts = new string[0];
        for (int i = 0; i < opts.Length; i += 1) {
            string tok = opts[i].Trim();
            if (tok.Length > 0) { cleanOpts.Push(tok); }
        }
        if (cleanOpts.Length >= 2 && cleanOpts.Length <= 4) {
            return this.MakeSegmentedEnumRow(elemId, propName, propName, cleanOpts, cleanOpts, cleanOpts[0]);
        }

        var row = new Grid();
        row.SetColumnDefinitions("96,*,16");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock(propName);
        lbl.FontSize = 10.5f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);

        string disp = mixed ? "— (Mixed) ▾" : ((curVal != null && curVal.Length > 0 ? curVal : "Default") + " ▾");
        var dropBtn = this.MakeTinyButton(disp, "Choose " + propName + " Enum Value", "Theme.BgInput", "Theme.TextPrimary", "");
        dropBtn.Height = 22.0f;
        dropBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
        this.MarkButtonLocalChrome(dropBtn);
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        for (int oi = 0; oi < cleanOpts.Length; oi += 1) {
            string capOpt = cleanOpts[oi];
            var mi = new MenuItem(capOpt);
            mi.Click += (object s, RoutedEventArgs e) => {
                self.CommitXamlAttrEdit(capId, capProp, capOpt);
            };
            cm.AddItem(mi);
        }
        dropBtn.ContextMenu = cm;
        dropBtn.Click += (object s, RoutedEventArgs e) => {
            cm.PlacementTarget = dropBtn;
            cm.IsOpen = true;
        };
        UIElement.SetGridColumn(dropBtn, 1);

        Button peg = this.BuildPropertyPegButton(elemId, propName, srcKind, curVal);
        UIElement.SetGridColumn(peg, 2);

        row.AddChild(lbl);
        row.AddChild(dropBtn);
        row.AddChild(peg);
        return row;
    }

    public string ParseThicknessSide(string raw, int sideIdx) {
        if (raw == null || raw.Length == 0 || raw == "—") { return "0"; }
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

    public NumericScrubber MakeMiniBoxSideScrubber(int elemId, string attrName, string curRaw, int sideIdx) {
        var self = this;
        int capId = elemId;
        string capAttr = attrName;
        string capRaw = curRaw == null ? "" : curRaw;
        int capSide = sideIdx;
        bool mixed = this.IsXamlPropMixed(attrName);
        float initSideVal = ParseUtil.ParseFloat(this.ParseThicknessSide(capRaw, sideIdx), 0.0f);

        string[] sideBadges = new string[4];
        sideBadges[0] = "L"; sideBadges[1] = "T"; sideBadges[2] = "R"; sideBadges[3] = "B";
        string[] sideNames = new string[4];
        sideNames[0] = "Left"; sideNames[1] = "Top"; sideNames[2] = "Right"; sideNames[3] = "Bottom";

        var sc = new NumericScrubber();
        sc.MinWidth = 44.0f;
        sc.Width = 52.0f;
        sc.Height = 21.0f;
        sc.Label = sideBadges[sideIdx];
        sc.Minimum = -2048.0f;
        sc.Maximum = 2048.0f;
        sc.Step = 1.0f;
        sc.Decimals = 0;
        sc.PropertyPath = attrName + "." + sideNames[sideIdx];
        sc.Value = initSideVal;
        sc.IsMixed = mixed;
        sc.HorizontalAlignment = HorizontalAlignment.Center;
        sc.VerticalAlignment = VerticalAlignment.Center;
        sc.SetToolTip(attrName + "." + sideNames[sideIdx] + " (Drag or Click to Edit)");
        sc.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
            self.CommitThicknessSideEdit(capId, capAttr, capRaw, capSide, EditorMath.IntToStr(ev.IntValue));
        };
        return sc;
    }

    // ========================================================================
    // Multi-Stop Gradient Preview Bar & Interaction
    // ========================================================================
    public string SampleGradientStopsAt(float normPos) {
        this.EnsureDefaultGradientStops();
        float u = Math.Clampf(normPos, 0.0f, 1.0f);
        int n = this._xamlGradStopOffsets.Length;
        // Build sorted local view
        var offs = new float[n];
        var cols = new string[n];
        for (int i = 0; i < n; i += 1) {
            offs[i] = this._xamlGradStopOffsets[i];
            cols[i] = this._xamlGradStopColors[i];
        }
        for (int i = 1; i < n; i += 1) {
            float ko = offs[i];
            string kc = cols[i];
            int j = i - 1;
            while (j >= 0 && offs[j] > ko) {
                offs[j + 1] = offs[j];
                cols[j + 1] = cols[j];
                j -= 1;
            }
            offs[j + 1] = ko;
            cols[j + 1] = kc;
        }
        if (u <= offs[0]) { return cols[0]; }
        if (u >= offs[n - 1]) { return cols[n - 1]; }
        for (int k = 0; k + 1 < n; k += 1) {
            if (u >= offs[k] && u <= offs[k + 1]) {
                float span = Math.Maxf(0.005f, offs[k + 1] - offs[k]);
                return this.InterpolateHexColor(cols[k], cols[k + 1], (u - offs[k]) / span);
            }
        }
        return cols[n - 1];
    }

    public string FormatSortedGradientStopsSpec() {
        this.EnsureDefaultGradientStops();
        int n = this._xamlGradStopOffsets.Length;
        var offs = new float[n];
        var cols = new string[n];
        for (int i = 0; i < n; i += 1) {
            offs[i] = Math.Clampf(this._xamlGradStopOffsets[i], 0.0f, 1.0f);
            cols[i] = this._xamlGradStopColors[i];
        }
        for (int i = 1; i < n; i += 1) {
            float ko = offs[i];
            string kc = cols[i];
            int j = i - 1;
            while (j >= 0 && offs[j] > ko) {
                offs[j + 1] = offs[j];
                cols[j + 1] = cols[j];
                j -= 1;
            }
            offs[j + 1] = ko;
            cols[j + 1] = kc;
        }
        string spec = "";
        for (int i = 0; i < n; i += 1) {
            if (i > 0) { spec = spec + ";"; }
            spec = spec + this.FormatFixed2(offs[i]) + ":" + cols[i];
        }
        return spec;
    }

    public void SyncSelectedGradientStopControls() {
        this.EnsureDefaultGradientStops();
        int idx = EditorMath.Clampi(this._xamlGradSelectedStop, 0, this._xamlGradStopOffsets.Length - 1);
        this._xamlGradSelectedStop = idx;
        this._suppressGradStopSync = true;
        if (this._xamlGradStopOffsetScrubber != null) {
            this._xamlGradStopOffsetScrubber.Value = this._xamlGradStopOffsets[idx];
        }
        if (this._xamlGradStopColorPicker != null) {
            this.ApplyHexToColorPicker(this._xamlGradStopColorPicker, this._xamlGradStopColors[idx], "#FF2563EB");
        }
        this._suppressGradStopSync = false;
    }

    public void RenderXamlGradientPreviewBar(DrawingContext dc) {
        if (dc == null) { return; }
        this.EnsureDefaultGradientStops();
        float w = (this._xamlGradPreviewBar != null && this._xamlGradPreviewBar.ActualWidth > 40.0f)
            ? this._xamlGradPreviewBar.ActualWidth
            : 220.0f;
        float h = 34.0f;
        float padX = 8.0f;
        float barW = Math.Maxf(24.0f, w - padX * 2.0f);
        float barH = 18.0f;

        dc.FillRect(0.0f, 0.0f, w, h, this.ThemeRgba("Theme.BgCanvas", 255u), -1);

        // Checkerboard under gradient bar
        uint chkA = ParseUtil.PackArgb(255u, 22u, 28u, 40u);
        uint chkB = ParseUtil.PackArgb(255u, 38u, 48u, 66u);
        dc.FillRect(padX, 2.0f, barW, barH, chkA, -1);
        int cols = EditorMath.Maxi(4, EditorMath.RoundToInt(barW / 8.0f));
        float cellW = barW / (float)cols;
        for (int cx = 0; cx < cols; cx += 1) {
            if (cx % 2 == 0) {
                dc.FillRect(padX + (float)cx * cellW, 2.0f, cellW, barH * 0.5f, chkB, -1);
            } else {
                dc.FillRect(padX + (float)cx * cellW, 2.0f + barH * 0.5f, cellW, barH * 0.5f, chkB, -1);
            }
        }

        // Smooth 48-slice interpolated gradient fill
        int slices = 48;
        float sw = barW / (float)slices;
        uint defCol = ParseUtil.PackArgb(255u, 37u, 99u, 235u);
        for (int s = 0; s < slices; s += 1) {
            float u = ((float)s + 0.5f) / (float)slices;
            string hx = this.SampleGradientStopsAt(u);
            uint col = ParseUtil.ParseHexColor(hx, defCol);
            dc.FillRect(padX + (float)s * sw, 2.0f, sw + 0.8f, barH, col, -1);
        }
        dc.StrokeRect(padX, 2.0f, barW, barH, this.ThemeRgba("Theme.BorderStrong", 210u), 1.0f);

        // Stop Diamonds
        uint whiteRgba = ParseUtil.PackArgb(255u, 255u, 255u, 255u);
        uint darkStroke = ParseUtil.PackArgb(255u, 15u, 23u, 42u);
        for (int i = 0; i < this._xamlGradStopOffsets.Length; i += 1) {
            float sx = padX + barW * Math.Clampf(this._xamlGradStopOffsets[i], 0.0f, 1.0f);
            bool isSel = (i == this._xamlGradSelectedStop);
            uint fillCol = ParseUtil.ParseHexColor(this._xamlGradStopColors[i], defCol);
            dc.DrawLine(sx, 2.0f, sx, 2.0f + barH, isSel ? whiteRgba : darkStroke, isSel ? 1.4f : 0.8f);
            dc.DrawPath("M 5 0 L 10 5 L 5 10 L 0 5 Z", sx - 5.0f, 22.0f, 10.0f, 10.0f,
                fillCol, isSel ? whiteRgba : this.ThemeRgba("Theme.Border", 255u), isSel ? 1.8f : 1.0f);
        }
    }

    public void OnGradientPreviewMouseDown(MouseButtonEventArgs e) {
        if (e == null || this._xamlGradPreviewBar == null) { return; }
        this.EnsureDefaultGradientStops();
        Point pt = e.GetPosition(this._xamlGradPreviewBar);
        float w = this._xamlGradPreviewBar.ActualWidth > 40.0f ? this._xamlGradPreviewBar.ActualWidth : 220.0f;
        float padX = 8.0f;
        float barW = Math.Maxf(24.0f, w - padX * 2.0f);
        float norm = Math.Clampf((pt.X - padX) / barW, 0.0f, 1.0f);

        int hitIdx = -1;
        float bestDist = 9.0f;
        for (int i = 0; i < this._xamlGradStopOffsets.Length; i += 1) {
            float sx = padX + barW * this._xamlGradStopOffsets[i];
            float d = Math.Absf(pt.X - sx);
            if (d <= bestDist) {
                bestDist = d;
                hitIdx = i;
            }
        }
        if (hitIdx >= 0) {
            this._xamlGradSelectedStop = hitIdx;
            this._xamlGradStopDragging = true;
            this.SyncSelectedGradientStopControls();
            this._xamlGradPreviewBar.CaptureMouse();
            this._xamlGradPreviewBar.InvalidateDraw();
            e.Handled = true;
            return;
        }

        // Click on empty gradient space -> insert a new stop with sampled color!
        string sampledHex = this.SampleGradientStopsAt(norm);
        float snapped = (float)EditorMath.RoundToInt(norm * 100.0f) * 0.01f;
        this._xamlGradStopOffsets.Push(snapped);
        this._xamlGradStopColors.Push(sampledHex);
        this._xamlGradSelectedStop = this._xamlGradStopOffsets.Length - 1;
        this._xamlGradStopDragging = true;
        this.SyncSelectedGradientStopControls();
        this._xamlGradPreviewBar.CaptureMouse();
        this._xamlGradPreviewBar.InvalidateDraw();
        e.Handled = true;
    }

    public void OnGradientPreviewMouseMove(MouseEventArgs e) {
        if (e == null || !this._xamlGradStopDragging || this._xamlGradPreviewBar == null) { return; }
        Point pt = e.GetPosition(this._xamlGradPreviewBar);
        float w = this._xamlGradPreviewBar.ActualWidth > 40.0f ? this._xamlGradPreviewBar.ActualWidth : 220.0f;
        float padX = 8.0f;
        float barW = Math.Maxf(24.0f, w - padX * 2.0f);
        float norm = (float)EditorMath.RoundToInt(Math.Clampf((pt.X - padX) / barW, 0.0f, 1.0f) * 100.0f) * 0.01f;
        int idx = EditorMath.Clampi(this._xamlGradSelectedStop, 0, this._xamlGradStopOffsets.Length - 1);
        this._xamlGradStopOffsets[idx] = norm;
        this.SyncSelectedGradientStopControls();
        this._xamlGradPreviewBar.InvalidateDraw();
    }

    public void OnGradientPreviewMouseUp(MouseButtonEventArgs e) {
        if (this._xamlGradStopDragging) {
            this._xamlGradStopDragging = false;
            if (this._xamlGradPreviewBar != null) { this._xamlGradPreviewBar.ReleaseMouseCapture(); }
            if (e != null) { e.Handled = true; }
        }
    }

    // ========================================================================
    // Top Inspector Mode & Sample Data Strip
    // ========================================================================
    public Border BuildXamlInspectorTopHeaderCard(string safeTag, int elemId, int line1) {
        var self = this;
        var card = this.MakeCtxCardBorder();
        var stack = new StackPanel();
        stack.Orientation = Orientation.Vertical;
        stack.Spacing = 4.0f;

        // Segmented Properties | Events ⚡ Toggle
        var modeGrid = new Grid();
        modeGrid.SetColumnDefinitions("*,*");
        modeGrid.ColumnSpacing = 3.0f;
        bool isProps = (this._xamlInspTopMode != "Events");
        bool isEvents = (this._xamlInspTopMode == "Events");

        var btnProps = this.MakeTinyButton("Properties", "Inspect & Scrub Element Properties",
            isProps ? "Theme.Accent" : "Theme.BgInput",
            isProps ? "Theme.TextOnAccent" : "Theme.TextSecondary", "");
        btnProps.Height = 22.0f;
        this.MarkButtonLocalChrome(btnProps);
        btnProps.Click += (object s, RoutedEventArgs e) => {
            self._xamlInspTopMode = "Properties";
            self.RebuildBlendXamlInspector(safeTag, elemId, line1);
        };
        UIElement.SetGridColumn(btnProps, 0);

        var btnEvents = this.MakeTinyButton("Events ⚡", "Inspect Routed Events & Generate .rs Handlers",
            isEvents ? "Theme.Accent" : "Theme.BgInput",
            isEvents ? "Theme.TextOnAccent" : "Theme.TextSecondary", "");
        btnEvents.Height = 22.0f;
        this.MarkButtonLocalChrome(btnEvents);
        btnEvents.Click += (object s, RoutedEventArgs e) => {
            self._xamlInspTopMode = "Events";
            self.RebuildBlendXamlInspector(safeTag, elemId, line1);
        };
        UIElement.SetGridColumn(btnEvents, 1);

        modeGrid.AddChild(btnProps);
        modeGrid.AddChild(btnEvents);
        stack.AddChild(modeGrid);

        // Design-Time Sample Data Strip (d:Data ON/OFF + + Mock JSON)
        var dataRow = new Grid();
        dataRow.SetColumnDefinitions("Auto,Auto,*");
        dataRow.ColumnSpacing = 4.0f;

        this._btnXamlSampleDataChip = this.MakeTinyButton(
            this._xamlSampleDataOn ? "d:Data ON" : "d:Data OFF",
            "Toggle Design-Time Sample Data & d:* Attributes on Live Artboard",
            this._xamlSampleDataOn ? "Theme.Success" : "Theme.BgInput",
            this._xamlSampleDataOn ? "Theme.TextOnAccent" : "Theme.TextMuted",
            "");
        this._btnXamlSampleDataChip.Height = 20.0f;
        this._btnXamlSampleDataChip.FontSize = 9.5f;
        this.MarkButtonLocalChrome(this._btnXamlSampleDataChip);
        this._btnXamlSampleDataChip.Click += (object s, RoutedEventArgs e) => {
            self._xamlSampleDataOn = !self._xamlSampleDataOn;
            self.RefreshXamlSampleDataBadgeVisuals();
            string enc = self.EncodePayloadPair("boolVal", self._xamlSampleDataOn ? "true" : "false") +
                         self.EncodePayloadPair("extra.enabled", self._xamlSampleDataOn ? "1" : "0");
            self.DispatchCommand("xaml_toggle_sample_data", enc);
        };
        UIElement.SetGridColumn(this._btnXamlSampleDataChip, 0);

        var btnGenJson = this.MakeTinyButton("+ Mock JSON", "Synthesize Sample Data JSON from ViewModel & {Binding} Paths", "Theme.BgInput", "Theme.AccentHover", "");
        btnGenJson.Height = 20.0f;
        btnGenJson.FontSize = 9.5f;
        this.MarkButtonLocalChrome(btnGenJson);
        btnGenJson.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_generate_sample_data", "");
        };
        UIElement.SetGridColumn(btnGenJson, 1);

        this._xamlSampleDatasetBadge = new TextBlock("");
        this._xamlSampleDatasetBadge.FontSize = 9.5f;
        this._xamlSampleDatasetBadge.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        this._xamlSampleDatasetBadge.VerticalAlignment = VerticalAlignment.Center;
        this._xamlSampleDatasetBadge.HorizontalAlignment = HorizontalAlignment.Right;
        this.BindThemeForeground(this._xamlSampleDatasetBadge, "Theme.TextMuted");
        UIElement.SetGridColumn(this._xamlSampleDatasetBadge, 2);

        dataRow.AddChild(this._btnXamlSampleDataChip);
        dataRow.AddChild(btnGenJson);
        dataRow.AddChild(this._xamlSampleDatasetBadge);
        stack.AddChild(dataRow);
        this.RefreshXamlSampleDataBadgeVisuals();

        if (this._xamlVsmRecording) {
            var recBanner = new Border();
            recBanner.CornerRadius = new CornerRadius(3.0f);
            recBanner.Padding = new Thickness(6.0f, 3.0f, 6.0f, 3.0f);
            this.BindThemeBackground(recBanner, "Theme.Danger");
            string grp = (this._xamlActiveVsmGroup != null && this._xamlActiveVsmGroup.Length > 0) ? this._xamlActiveVsmGroup : "CommonStates";
            var recTb = new TextBlock("● REC State Delta -> " + grp + " / " + this._xamlActiveVsmState);
            recTb.FontSize = 9.5f;
            recTb.FontWeight = "Bold";
            this.BindThemeForeground(recTb, "Theme.TextOnAccent");
            recBanner.Child = recTb;
            stack.AddChild(recBanner);
        }

        card.Child = stack;
        return card;
    }

    // ========================================================================
    // Events ⚡ Tab Builder
    // ========================================================================
    public void AppendXamlEventsTabCards(string safeTag, int elemId) {
        var self = this;
        int capId = elemId;
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle("Routed Events ⚡ (<" + safeTag + ">)"));
        var evCard = this.MakeCtxCardBorder();
        var evStack = new StackPanel();
        evStack.Orientation = Orientation.Vertical;
        evStack.Spacing = 4.0f;

        var evNames = new string[0];
        var evHandlers = new string[0];
        var evLines = new int[0];

        if (this._xamlEventNames != null && this._xamlEventNames.Length > 0) {
            for (int i = 0; i < this._xamlEventNames.Length; i += 1) {
                evNames.Push(this._xamlEventNames[i]);
                evHandlers.Push(this._xamlEventHandlers[i]);
                evLines.Push(this._xamlEventLines[i]);
            }
        } else {
            // Schema fallback routed events when not yet pushed by C++
            if (safeTag == "Button") { evNames.Push("Click"); }
            if (safeTag == "CheckBox" || safeTag == "RadioButton") {
                evNames.Push("Checked");
                evNames.Push("Unchecked");
                evNames.Push("Click");
            }
            if (safeTag == "TextBox") { evNames.Push("TextChanged"); }
            if (safeTag == "Slider" || safeTag == "ProgressBar") { evNames.Push("ValueChanged"); }
            if (safeTag == "ComboBox" || safeTag == "ListBox" || safeTag == "TreeView") { evNames.Push("SelectionChanged"); }
            evNames.Push("Loaded");
            evNames.Push("MouseEnter");
            evNames.Push("MouseLeave");
            evNames.Push("MouseLeftButtonDown");
            for (int fi = 0; fi < evNames.Length; fi += 1) {
                evHandlers.Push(this.FindStagedXamlPropVal(evNames[fi], ""));
                evLines.Push(0);
            }
        }

        string selElemName = this.GetSelectedXamlElementName();
        string stem = selElemName.Length > 0 ? selElemName : safeTag;

        for (int ei = 0; ei < evNames.Length; ei += 1) {
            string capEv = evNames[ei];
            string curH = evHandlers[ei] == null ? "" : evHandlers[ei];
            int ln1 = evLines[ei];
            bool hasH = (curH.Length > 0);
            string suggested = "On" + stem + capEv;

            var row = new Grid();
            row.SetColumnDefinitions("86,*,Auto,Auto");
            row.ColumnSpacing = 3.0f;

            var lbl = new TextBlock("⚡ " + capEv);
            lbl.FontSize = 10.0f;
            lbl.FontWeight = hasH ? "Bold" : "Normal";
            lbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(lbl, hasH ? "Theme.Warning" : "Theme.TextSecondary");
            UIElement.SetGridColumn(lbl, 0);

            TextBox hBox = this.MakeCompactXamlTextBox(curH, suggested, 10.0f);
            UIElement.SetGridColumn(hBox, 1);
            hBox.KeyDown += (object s, KeyEventArgs ke) => {
                if (ke.Key == KeyCode.Enter) {
                    string targetHandler = hBox.Text == null ? "" : hBox.Text.Trim();
                    if (targetHandler.Length == 0) {
                        self.RemoveXamlAttrEdit(capId, capEv);
                    } else {
                        string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                     self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                                     self.EncodePayloadPair("propPath", capEv) +
                                     self.EncodePayloadPair("textPayload", targetHandler);
                        self.DispatchCommand("xaml_bind_event_handler", enc);
                    }
                    ke.Handled = true;
                }
            };

            string actLbl = hasH ? (ln1 > 0 ? ("↗ L" + EditorMath.IntToStr(ln1)) : "↗ Code") : "+ Handler";
            string actTip = hasH
                ? ("Jump to '" + curH + "' in RealScript Code-Behind")
                : ("Generate & Bind '" + suggested + "' in RealScript Code-Behind");
            var btnAct = this.MakeTinyButton(actLbl, actTip,
                hasH ? "Theme.AccentSubtle" : "Theme.BgInput",
                hasH ? "Theme.AccentHover" : "Theme.Success", "");
            btnAct.Height = 22.0f;
            btnAct.FontSize = 9.5f;
            this.MarkButtonLocalChrome(btnAct);
            btnAct.Click += (object s, RoutedEventArgs e) => {
                string typed = (hBox.Text != null && hBox.Text.Trim().Length > 0) ? hBox.Text.Trim() : suggested;
                string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                             self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                             self.EncodePayloadPair("propPath", capEv) +
                             self.EncodePayloadPair("textPayload", typed) +
                             self.EncodePayloadPair("codeLine", EditorMath.IntToStr(ln1));
                self.DispatchCommand("xaml_bind_event_handler", enc);
            };
            UIElement.SetGridColumn(btnAct, 2);

            row.AddChild(lbl);
            row.AddChild(hBox);
            row.AddChild(btnAct);

            if (hasH) {
                var btnUnbind = this.MakeTinyButton("×", "Unbind Event Handler", "Theme.BgInput", "Theme.Danger", "");
                btnUnbind.Width = 20.0f;
                btnUnbind.Height = 22.0f;
                this.MarkButtonLocalChrome(btnUnbind);
                btnUnbind.Click += (object s, RoutedEventArgs e) => {
                    self.RemoveXamlAttrEdit(capId, capEv);
                };
                UIElement.SetGridColumn(btnUnbind, 3);
                row.AddChild(btnUnbind);
            }

            evStack.AddChild(row);
        }

        evCard.Child = evStack;
        this._xamlPropsPanel.AddChild(evCard);
    }

    public bool IsCoreCuratedXamlProp(string pn) {
        return pn == "Background" || pn == "Foreground" || pn == "BorderBrush" ||
               pn == "Margin" || pn == "Padding" || pn == "Width" || pn == "Height" ||
               pn == "MinWidth" || pn == "MaxWidth" ||
               pn == "HorizontalAlignment" || pn == "VerticalAlignment" || pn == "CornerRadius" ||
               pn == "Grid.Row" || pn == "Grid.Column" || pn == "Grid.RowSpan" || pn == "Grid.ColumnSpan" ||
               pn == "Canvas.Left" || pn == "Canvas.Top" || pn == "Panel.ZIndex" ||
               pn == "Orientation" || pn == "Spacing" || pn == "Text" || pn == "Content" || pn == "Source" ||
               pn == "Value" || pn == "Minimum" || pn == "Maximum" ||
               pn == "FontSize" || pn == "FontWeight" || pn == "TextAlignment" || pn == "TextWrapping" ||
               pn == "Opacity" || pn == "BorderThickness" || pn == "Visibility" ||
               pn == "RenderTransform" || pn == "x:Name" || pn == "Style" || pn == "Command";
    }

    public UIElement BuildSchemaDrivenPropRow(int elemId, int schemaIdx) {
        string pName = this._xamlSchemaPropNames[schemaIdx];
        string pKind = this._xamlSchemaPropKinds[schemaIdx];
        string enumCsv = this._xamlSchemaEnumCsvs[schemaIdx];
        string curVal = this.FindStagedXamlPropVal(pName, this._xamlSchemaCurVals[schemaIdx]);
        int srcKind = this.FindStagedXamlPropSource(pName);
        if (srcKind == 0) { srcKind = this._xamlSchemaSourceKinds[schemaIdx]; }
        bool mixed = this._xamlSchemaIsMixed[schemaIdx];

        if ((pKind == "Enum" || pKind == "enum") || (enumCsv != null && enumCsv.Length > 0)) {
            return this.MakeDropdownEnumRow(elemId, pName, enumCsv, curVal, srcKind, mixed);
        }
        if (pKind == "Bool" || pKind == "Boolean" || pKind == "bool") {
            string[] bVals = new string[2]; bVals[0] = "True"; bVals[1] = "False";
            return this.MakeSegmentedEnumRow(elemId, pName, pName, bVals, bVals, "False");
        }
        if (pKind == "Float" || pKind == "Double" || pKind == "Length" || pKind == "Number") {
            return this.MakeXamlScrubberRow(elemId, pName, pName, "#", 0.0f, -10000.0f, 10000.0f, 0.5f, 2, true);
        }
        if (pKind == "Int" || pKind == "Integer" || pKind == "int") {
            return this.MakeXamlScrubberRow(elemId, pName, pName, "#", 0.0f, -10000.0f, 10000.0f, 1.0f, 0, true);
        }
        return this.MakeBlendPropRow(elemId, pName, curVal, srcKind);
    }

    // ========================================================================
    // Main Inspector Rebuild Entrypoint
    // ========================================================================
    public void RebuildBlendXamlInspector(string tagName, int elemId, int line1) {
        if (this._xamlPropsPanel == null) { return; }
        this.ClearPanelChildrenSafely(this._xamlPropsPanel);
        this._xamlLastInspectedTag = tagName == null ? "" : tagName;
        this._xamlLastInspectedLine1 = line1;

        string safeTag = (tagName == null || tagName.Length == 0) ? "Element" : tagName;
        this._xamlPropsPanel.AddChild(this.BuildXamlInspectorTopHeaderCard(safeTag, elemId, line1));

        if (elemId < 0) {
            var emptyCard = this.MakeCtxCardBorder();
            var emptyTb = new TextBlock("Select an element on the XAML Artboard or in Objects & Timeline to inspect layout, brushes, gradients, bindings, and events.");
            emptyTb.FontSize = 10.5f;
            emptyTb.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            emptyCard.Child = emptyTb;
            this._xamlPropsPanel.AddChild(emptyCard);
            return;
        }

        var self = this;
        int capId = elemId;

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
            string initBv = this.FindStagedXamlPropVal(this._xamlInspBrushTarget, "");
            if (initBv.StartsWith("{")) { this._xamlInspBrushMode = "Resource"; }
            else if (initBv.Contains("RadialGradient")) { this._xamlInspBrushMode = "Radial"; }
            else if (initBv.Contains("LinearGradient")) { this._xamlInspBrushMode = "Linear"; }
            else { this._xamlInspBrushMode = "Solid"; }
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

        int multiCount = (this._xamlMultiSelIds != null && this._xamlMultiSelIds.Length > 1) ? this._xamlMultiSelIds.Length : 1;
        string headerBadgeTxt = multiCount > 1
            ? ("<" + safeTag + "> (+" + EditorMath.IntToStr(multiCount - 1) + ")")
            : ("<" + safeTag + ">");
        var tagBadge = new TextBlock(headerBadgeTxt);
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

        var btnTplCopy = this.MakeTinyButton("Tpl", "Edit Template -> Edit a Copy...", "Theme.BgInput", "Theme.Purple", "");
        btnTplCopy.Height = 20.0f;
        btnTplCopy.FontSize = 9.5f;
        this.MarkButtonLocalChrome(btnTplCopy);
        btnTplCopy.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("textPayload", safeTag + "TemplateStyle");
            self.DispatchCommand("xaml_edit_template_copy", enc);
        };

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

        quickActRow.AddChild(btnTplCopy);
        quickActRow.AddChild(btnDup);
        quickActRow.AddChild(btnWrapG);
        quickActRow.AddChild(btnUnwrap);
        quickActRow.AddChild(btnDel);

        idTopRow.AddChild(tagRow);
        idTopRow.AddChild(quickActRow);
        idStack.AddChild(idTopRow);

        idStack.AddChild(this.MakeBlendPropRow(elemId, "x:Name", this.FindStagedXamlPropVal("x:Name", ""), this.FindStagedXamlPropSource("x:Name")));
        string[] visVals = new string[3];
        visVals[0] = "Visible"; visVals[1] = "Hidden"; visVals[2] = "Collapsed";
        idStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Visibility", "Visibility", visVals, visVals, "Visible"));

        idCard.Child = idStack;
        this._xamlPropsPanel.AddChild(idCard);

        // ====================================================================
        // Events ⚡ Mode Branch
        // ====================================================================
        if (this._xamlInspTopMode == "Events") {
            this.AppendXamlEventsTabCards(safeTag, elemId);
            return;
        }

        // ====================================================================
        // Filtered Property Search Mode
        // ====================================================================
        string fq = this._xamlInspFilterQuery == null ? "" : this._xamlInspFilterQuery.Trim().ToLower();
        if (fq.Length > 0) {
            this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle("Filtered Properties (\"" + fq + "\")"));
            var fCard = this.MakeCtxCardBorder();
            var fStack = new StackPanel();
            fStack.Orientation = Orientation.Vertical;
            fStack.Spacing = 4.0f;
            var seenNames = new string[0];
            int matchCount = 0;

            if (this._xamlSchemaPropNames != null) {
                for (int si = 0; si < this._xamlSchemaPropNames.Length; si += 1) {
                    string sn = this._xamlSchemaPropNames[si];
                    string sv = this._xamlSchemaCurVals[si];
                    if (sn.ToLower().Contains(fq) || (sv != null && sv.ToLower().Contains(fq))) {
                        fStack.AddChild(this.BuildSchemaDrivenPropRow(elemId, si));
                        seenNames.Push(sn);
                        matchCount += 1;
                    }
                }
            }
            if (this._xamlPropNames != null) {
                for (int fi = 0; fi < this._xamlPropNames.Length; fi += 1) {
                    string pName = this._xamlPropNames[fi];
                    bool already = false;
                    for (int k = 0; k < seenNames.Length; k += 1) {
                        if (seenNames[k] == pName) { already = true; break; }
                    }
                    if (already) { continue; }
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
        // Card 1: Brushes, Multi-Stop Gradients & Opacity Scrubber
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
                string nextBv = self.FindStagedXamlPropVal(capBt, "");
                if (nextBv.StartsWith("{")) { self._xamlInspBrushMode = "Resource"; }
                else if (nextBv.Contains("RadialGradient")) { self._xamlInspBrushMode = "Radial"; }
                else if (nextBv.Contains("LinearGradient")) { self._xamlInspBrushMode = "Linear"; }
                else if (self._xamlInspBrushMode == "None") { self._xamlInspBrushMode = "Solid"; }
                self.RebuildBlendXamlInspector(safeTag, capId, line1);
            };
            targetTabs.AddChild(tabBtn);
        }
        brushStack.AddChild(targetTabs);

        string activeBrushProp = this._xamlInspBrushTarget;
        string curBrushVal = this.FindStagedXamlPropVal(activeBrushProp, "");
        int curBrushSrc = this.FindStagedXamlPropSource(activeBrushProp);

        // Mode Strip: None | Solid | Linear | Radial | Resource
        var brushModesRow = new Grid();
        brushModesRow.SetColumnDefinitions("*,*,*,*,*");
        brushModesRow.ColumnSpacing = 2.0f;
        string[] bModes = new string[5];
        bModes[0] = "None"; bModes[1] = "Solid"; bModes[2] = "Linear"; bModes[3] = "Radial"; bModes[4] = "Resource";
        for (int bmi = 0; bmi < 5; bmi += 1) {
            string capBm = bModes[bmi];
            bool bmOn = (this._xamlInspBrushMode == capBm);
            var bmBtn = this.MakeTinyButton(capBm, capBm + " Brush Editor Mode",
                bmOn ? "Theme.AccentSubtle" : "Theme.BgInput",
                bmOn ? "Theme.AccentHover" : "Theme.TextMuted", "");
            bmBtn.Height = 20.0f;
            bmBtn.FontSize = 9.2f;
            this.MarkButtonLocalChrome(bmBtn);
            UIElement.SetGridColumn(bmBtn, bmi);
            bmBtn.Click += (object s, RoutedEventArgs e) => {
                self._xamlInspBrushMode = capBm;
                if (capBm == "None") {
                    self.RemoveXamlAttrEdit(capId, activeBrushProp);
                } else {
                    self.RebuildBlendXamlInspector(safeTag, capId, line1);
                }
            };
            brushModesRow.AddChild(bmBtn);
        }
        brushStack.AddChild(brushModesRow);

        if (this._xamlInspBrushMode == "None") {
            var noneRow = new Grid();
            noneRow.SetColumnDefinitions("*,Auto");
            noneRow.ColumnSpacing = 4.0f;
            var noneTb = new TextBlock(activeBrushProp + " unset / transparent");
            noneTb.FontSize = 9.8f;
            noneTb.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(noneTb, "Theme.TextMuted");
            UIElement.SetGridColumn(noneTb, 0);
            var btnTrans = this.MakeTinyButton("#00000000", "Explicit Transparent SolidColorBrush", "Theme.BgInput", "Theme.TextSecondary", "");
            this.MarkButtonLocalChrome(btnTrans);
            btnTrans.Click += (object s, RoutedEventArgs e) => {
                self.CommitXamlAttrEdit(capId, activeBrushProp, "#00000000");
            };
            UIElement.SetGridColumn(btnTrans, 1);
            noneRow.AddChild(noneTb);
            noneRow.AddChild(btnTrans);
            brushStack.AddChild(noneRow);
        } else if (this._xamlInspBrushMode == "Linear" || this._xamlInspBrushMode == "Radial") {
            this.EnsureDefaultGradientStops();
            bool isRadial = (this._xamlInspBrushMode == "Radial");

            this._xamlGradPreviewBar = new CustomDrawElement((DrawingContext dc) => {
                self.RenderXamlGradientPreviewBar(dc);
            });
            this._xamlGradPreviewBar.Height = 34.0f;
            this._xamlGradPreviewBar.ClipToBounds = true;
            this._xamlGradPreviewBar.SetToolTip("Click bar to add GradientStop, drag diamond handles (0.00 .. 1.00)");
            this._xamlGradPreviewBar.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                self.OnGradientPreviewMouseDown(e);
            };
            this._xamlGradPreviewBar.MouseMove += (object s, MouseEventArgs e) => {
                self.OnGradientPreviewMouseMove(e);
            };
            this._xamlGradPreviewBar.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
                self.OnGradientPreviewMouseUp(e);
            };
            brushStack.AddChild(this._xamlGradPreviewBar);

            // Selected Stop Offset Scrubber + Add/Remove Stop
            var stopCtrlRow = new Grid();
            stopCtrlRow.SetColumnDefinitions("*,Auto,Auto");
            stopCtrlRow.ColumnSpacing = 4.0f;

            int selStop = EditorMath.Clampi(this._xamlGradSelectedStop, 0, this._xamlGradStopOffsets.Length - 1);
            this._xamlGradStopOffsetScrubber = new NumericScrubber();
            this._xamlGradStopOffsetScrubber.Height = 23.0f;
            this._xamlGradStopOffsetScrubber.Label = "Pos";
            this._xamlGradStopOffsetScrubber.Minimum = 0.0f;
            this._xamlGradStopOffsetScrubber.Maximum = 1.0f;
            this._xamlGradStopOffsetScrubber.Step = 0.01f;
            this._xamlGradStopOffsetScrubber.Decimals = 2;
            this._xamlGradStopOffsetScrubber.Value = this._xamlGradStopOffsets[selStop];
            this._xamlGradStopOffsetScrubber.ValueChanged += (object s, ValueEditLifecycleEventArgs ev) => {
                if (self._suppressGradStopSync) { return; }
                int si = EditorMath.Clampi(self._xamlGradSelectedStop, 0, self._xamlGradStopOffsets.Length - 1);
                self._xamlGradStopOffsets[si] = Math.Clampf(ev.NewValue, 0.0f, 1.0f);
                if (self._xamlGradPreviewBar != null) { self._xamlGradPreviewBar.InvalidateDraw(); }
            };
            UIElement.SetGridColumn(this._xamlGradStopOffsetScrubber, 0);

            var btnAddStop = this.MakeTinyButton("+ Stop", "Insert Midpoint GradientStop", "Theme.BgInput", "Theme.AccentHover", "");
            btnAddStop.Height = 23.0f;
            this.MarkButtonLocalChrome(btnAddStop);
            btnAddStop.Click += (object s, RoutedEventArgs e) => {
                self._xamlGradStopOffsets.Push(0.50f);
                self._xamlGradStopColors.Push(self.SampleGradientStopsAt(0.50f));
                self._xamlGradSelectedStop = self._xamlGradStopOffsets.Length - 1;
                self.SyncSelectedGradientStopControls();
                if (self._xamlGradPreviewBar != null) { self._xamlGradPreviewBar.InvalidateDraw(); }
            };
            UIElement.SetGridColumn(btnAddStop, 1);

            var btnDelStop = this.MakeTinyButton("Del", "Delete Selected GradientStop (Min 2 Stops)", "Theme.BgInput", "Theme.Danger", "");
            btnDelStop.Height = 23.0f;
            this.MarkButtonLocalChrome(btnDelStop);
            btnDelStop.Click += (object s, RoutedEventArgs e) => {
                if (self._xamlGradStopOffsets.Length <= 2) { return; }
                int rem = EditorMath.Clampi(self._xamlGradSelectedStop, 0, self._xamlGradStopOffsets.Length - 1);
                var nO = new float[0];
                var nC = new string[0];
                for (int gi = 0; gi < self._xamlGradStopOffsets.Length; gi += 1) {
                    if (gi == rem) { continue; }
                    nO.Push(self._xamlGradStopOffsets[gi]);
                    nC.Push(self._xamlGradStopColors[gi]);
                }
                self._xamlGradStopOffsets = nO;
                self._xamlGradStopColors = nC;
                self._xamlGradSelectedStop = EditorMath.Clampi(rem, 0, nO.Length - 1);
                self.SyncSelectedGradientStopControls();
                if (self._xamlGradPreviewBar != null) { self._xamlGradPreviewBar.InvalidateDraw(); }
            };
            UIElement.SetGridColumn(btnDelStop, 2);

            stopCtrlRow.AddChild(this._xamlGradStopOffsetScrubber);
            stopCtrlRow.AddChild(btnAddStop);
            stopCtrlRow.AddChild(btnDelStop);
            brushStack.AddChild(stopCtrlRow);

            // Selected Stop ColorPicker
            this._xamlGradStopColorPicker = new ColorPicker();
            this._xamlGradStopColorPicker.PropertyPath = activeBrushProp + ".GradientStop";
            this.ApplyHexToColorPicker(this._xamlGradStopColorPicker, this._xamlGradStopColors[selStop], "#FF2563EB");
            this._xamlGradStopColorPicker.ColorChanged += (object s, ValueEditLifecycleEventArgs ev) => {
                if (self._suppressGradStopSync) { return; }
                int si = EditorMath.Clampi(self._xamlGradSelectedStop, 0, self._xamlGradStopColors.Length - 1);
                if (ev.NewText != null && ev.NewText.StartsWith("#")) {
                    self._xamlGradStopColors[si] = ev.NewText;
                    if (self._xamlGradPreviewBar != null) { self._xamlGradPreviewBar.InvalidateDraw(); }
                }
            };
            this._xamlGradStopColorPicker.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                if (self._suppressGradStopSync) { return; }
                int si = EditorMath.Clampi(self._xamlGradSelectedStop, 0, self._xamlGradStopColors.Length - 1);
                if (ev.NewText != null && ev.NewText.StartsWith("#")) {
                    self._xamlGradStopColors[si] = ev.NewText;
                    if (self._xamlGradPreviewBar != null) { self._xamlGradPreviewBar.InvalidateDraw(); }
                }
            };
            brushStack.AddChild(this._xamlGradStopColorPicker);

            // Angle Chips (0°, 45°, 90°, 180°) + Apply Gradient Button
            var angleRow = new Grid();
            angleRow.SetColumnDefinitions("Auto,Auto,Auto,Auto,*");
            angleRow.ColumnSpacing = 3.0f;
            float[] angles = new float[4];
            angles[0] = 0.0f; angles[1] = 45.0f; angles[2] = 90.0f; angles[3] = 180.0f;
            string[] angleLbls = new string[4];
            angleLbls[0] = "0°"; angleLbls[1] = "45°"; angleLbls[2] = "90°"; angleLbls[3] = "180°";
            for (int ai = 0; ai < 4; ai += 1) {
                float capAng = angles[ai];
                bool angOn = (!isRadial && Math.Absf(this._xamlGradAngleDeg - capAng) < 0.5f);
                var aChip = this.MakeTinyButton(angleLbls[ai], "LinearGradient Angle " + angleLbls[ai],
                    angOn ? "Theme.AccentSubtle" : "Theme.BgInput",
                    angOn ? "Theme.AccentHover" : "Theme.TextSecondary", "");
                aChip.Height = 22.0f;
                aChip.FontSize = 9.2f;
                this.MarkButtonLocalChrome(aChip);
                UIElement.SetGridColumn(aChip, ai);
                aChip.Click += (object s, RoutedEventArgs e) => {
                    self._xamlGradAngleDeg = capAng;
                    self.RebuildBlendXamlInspector(safeTag, capId, line1);
                };
                angleRow.AddChild(aChip);
            }

            var btnApplyGrad = this.MakeTinyButton("Apply Gradient",
                "Write <" + (isRadial ? "RadialGradientBrush" : "LinearGradientBrush") + "> to <" + safeTag + "." + activeBrushProp + ">",
                "Theme.Accent", "Theme.TextOnAccent", "");
            btnApplyGrad.Height = 22.0f;
            btnApplyGrad.FontSize = 9.5f;
            btnApplyGrad.HorizontalAlignment = HorizontalAlignment.Stretch;
            this.MarkButtonLocalChrome(btnApplyGrad);
            btnApplyGrad.Click += (object s, RoutedEventArgs e) => {
                string stopsSpec = self.FormatSortedGradientStopsSpec();
                string gEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("propPath", activeBrushProp) +
                              self.EncodePayloadPair("extra.isRadial", isRadial ? "1" : "0") +
                              self.EncodePayloadPair("extra.angleDeg", self.FormatFixed2(self._xamlGradAngleDeg)) +
                              self.EncodePayloadPair("extra.stopsSpec", stopsSpec) +
                              self.BuildVsmRecordingExtraPayload();
                self.DispatchCommand("xaml_set_gradient_brush", gEnc);
            };
            UIElement.SetGridColumn(btnApplyGrad, 4);
            angleRow.AddChild(btnApplyGrad);
            brushStack.AddChild(angleRow);
        } else if (this._xamlInspBrushMode == "Resource") {
            var resChipRow = new WrapPanel();
            resChipRow.Orientation = Orientation.Horizontal;
            resChipRow.Spacing = 3.0f;
            string[] resKeys = new string[6];
            resKeys[0] = "Theme.Accent"; resKeys[1] = "Theme.BgPanel"; resKeys[2] = "Theme.BgSurface";
            resKeys[3] = "Theme.TextPrimary"; resKeys[4] = "Theme.Border"; resKeys[5] = "Theme.Success";
            string[] resShort = new string[6];
            resShort[0] = "{Accent}"; resShort[1] = "{BgPanel}"; resShort[2] = "{Surface}";
            resShort[3] = "{Text}"; resShort[4] = "{Border}"; resShort[5] = "{Success}";
            for (int ri = 0; ri < 6; ri += 1) {
                string fullExpr = "{DynamicResource " + resKeys[ri] + "}";
                string capExpr = fullExpr;
                var rBtn = this.MakeTinyButton(resShort[ri], "Bind " + activeBrushProp + " to " + fullExpr,
                    curBrushVal == fullExpr ? "Theme.AccentSubtle" : "Theme.BgInput",
                    curBrushVal == fullExpr ? "Theme.AccentHover" : "Theme.TextMuted", "");
                rBtn.Height = 20.0f;
                rBtn.FontSize = 9.5f;
                this.MarkButtonLocalChrome(rBtn);
                rBtn.Click += (object s, RoutedEventArgs e) => {
                    self.CommitXamlAttrEdit(capId, activeBrushProp, capExpr);
                };
                resChipRow.AddChild(rBtn);
            }
            if (this._xamlResKeys != null) {
                for (int pri = 0; pri < this._xamlResKeys.Length && pri < 8; pri += 1) {
                    string pk = this._xamlResKeys[pri];
                    string fullP = "{DynamicResource " + pk + "}";
                    string capFullP = fullP;
                    var pBtn = this.MakeTinyButton("{" + pk + "}", "Bind to Project Resource " + fullP,
                        curBrushVal == fullP ? "Theme.AccentSubtle" : "Theme.BgInput",
                        curBrushVal == fullP ? "Theme.AccentHover" : "Theme.Success", "");
                    pBtn.Height = 20.0f;
                    pBtn.FontSize = 9.2f;
                    this.MarkButtonLocalChrome(pBtn);
                    pBtn.Click += (object s, RoutedEventArgs e) => {
                        self.CommitXamlAttrEdit(capId, activeBrushProp, capFullP);
                    };
                    resChipRow.AddChild(pBtn);
                }
            }
            brushStack.AddChild(resChipRow);
            brushStack.AddChild(this.MakeBlendPropRow(elemId, activeBrushProp, curBrushVal, curBrushSrc));
        } else {
            // Solid Mode: Embedded ColorPicker + 14 Curated HUD Swatches
            var solidPickerRow = new Grid();
            solidPickerRow.SetColumnDefinitions("*,16");
            solidPickerRow.ColumnSpacing = 4.0f;

            var solidPicker = new ColorPicker();
            solidPicker.PropertyPath = activeBrushProp;
            solidPicker.IsMixed = this.IsXamlPropMixed(activeBrushProp);
            this.ApplyHexToColorPicker(solidPicker, curBrushVal, "#FF2563EB");
            solidPicker.ColorChanged += (object s, ValueEditLifecycleEventArgs ev) => {
                if (ev.NewText != null && ev.NewText.StartsWith("#")) {
                    self.PreviewLiveAttrOnArtboard(activeBrushProp, 0.0f, ev.NewText);
                }
            };
            solidPicker.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                if (ev.NewText != null && ev.NewText.Length > 0) {
                    self.CommitXamlAttrEdit(capId, activeBrushProp, ev.NewText);
                }
            };
            UIElement.SetGridColumn(solidPicker, 0);

            Button solidPeg = this.BuildPropertyPegButton(elemId, activeBrushProp, curBrushSrc, curBrushVal);
            UIElement.SetGridColumn(solidPeg, 1);
            solidPickerRow.AddChild(solidPicker);
            solidPickerRow.AddChild(solidPeg);
            brushStack.AddChild(solidPickerRow);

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
        }

        // Opacity Scrubber (Step = 0.02) + Quick Presets
        brushStack.AddChild(this.MakeXamlScrubberRow(elemId, "Opacity", "Opacity", "α", 1.0f, 0.0f, 1.0f, 0.02f, 2, true));

        brushCard.Child = brushStack;
        this._xamlPropsPanel.AddChild(brushCard);

        // ====================================================================
        // Card 2: Layout, NumericScrubbers & Box Model
        // ====================================================================
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle("Layout & Constraints"));
        var layoutCard = this.MakeCtxCardBorder();
        var layoutStack = new StackPanel();
        layoutStack.Orientation = Orientation.Vertical;
        layoutStack.Spacing = 5.0f;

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
                             self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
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

        // Visual MARGIN Box with NumericScrubbers (Step = 1.0)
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
        outerGrid.SetRowDefinitions("23,36,23");
        outerGrid.SetColumnDefinitions("56,*,56");

        var mBadge = new TextBlock("MARGIN");
        mBadge.FontSize = 8.5f;
        mBadge.FontWeight = "Bold";
        this.BindThemeForeground(mBadge, "Theme.TextMuted");
        mBadge.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridRow(mBadge, 0);
        UIElement.SetGridColumn(mBadge, 0);
        outerGrid.AddChild(mBadge);

        NumericScrubber mTop = this.MakeMiniBoxSideScrubber(elemId, "Margin", curMargin, 1);
        UIElement.SetGridRow(mTop, 0);
        UIElement.SetGridColumn(mTop, 1);
        outerGrid.AddChild(mTop);

        Button marginPeg = this.BuildPropertyPegButton(elemId, "Margin", this.FindStagedXamlPropSource("Margin"), curMargin);
        marginPeg.HorizontalAlignment = HorizontalAlignment.Right;
        UIElement.SetGridRow(marginPeg, 0);
        UIElement.SetGridColumn(marginPeg, 2);
        outerGrid.AddChild(marginPeg);

        NumericScrubber mLeft = this.MakeMiniBoxSideScrubber(elemId, "Margin", curMargin, 0);
        UIElement.SetGridRow(mLeft, 1);
        UIElement.SetGridColumn(mLeft, 0);
        outerGrid.AddChild(mLeft);

        var centerBox = new Border();
        this.BindThemeBackground(centerBox, "Theme.BgSurface");
        this.BindThemeBorder(centerBox, "Theme.BorderStrong");
        centerBox.BorderThickness = new Thickness(1.0f);
        centerBox.CornerRadius = new CornerRadius(4.0f);
        centerBox.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        var centerLbl = new TextBlock("<" + safeTag + "> " + curWStr + "×" + curHStr);
        centerLbl.FontSize = 9.2f;
        centerLbl.FontFamily = "JetBrains Mono, Cascadia Code, Consolas";
        centerLbl.HorizontalAlignment = HorizontalAlignment.Center;
        centerLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(centerLbl, "Theme.AccentHover");
        centerBox.Child = centerLbl;
        UIElement.SetGridRow(centerBox, 1);
        UIElement.SetGridColumn(centerBox, 1);
        outerGrid.AddChild(centerBox);

        NumericScrubber mRight = this.MakeMiniBoxSideScrubber(elemId, "Margin", curMargin, 2);
        UIElement.SetGridRow(mRight, 1);
        UIElement.SetGridColumn(mRight, 2);
        outerGrid.AddChild(mRight);

        NumericScrubber mBottom = this.MakeMiniBoxSideScrubber(elemId, "Margin", curMargin, 3);
        UIElement.SetGridRow(mBottom, 2);
        UIElement.SetGridColumn(mBottom, 1);
        outerGrid.AddChild(mBottom);

        outerBox.Child = outerGrid;
        layoutStack.AddChild(outerBox);

        // 4-Column PADDING Strip with NumericScrubbers (Step = 1.0)
        var padRow = new Grid();
        padRow.SetColumnDefinitions("48,*,*,*,*,16");
        padRow.ColumnSpacing = 2.0f;
        var padLbl = new TextBlock("Pad");
        padLbl.FontSize = 10.0f;
        int padSrc = this.FindStagedXamlPropSource("Padding");
        padLbl.FontWeight = padSrc != 0 ? "Bold" : "Normal";
        this.BindThemeForeground(padLbl, padSrc != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        padLbl.VerticalAlignment = VerticalAlignment.Center;
        padLbl.SetToolTip("Padding (L, T, R, B)");
        UIElement.SetGridColumn(padLbl, 0);
        padRow.AddChild(padLbl);
        for (int psi = 0; psi < 4; psi += 1) {
            NumericScrubber pSc = this.MakeMiniBoxSideScrubber(elemId, "Padding", curPadding, psi);
            pSc.MinWidth = 38.0f;
            pSc.Width = 0.0f;
            pSc.HorizontalAlignment = HorizontalAlignment.Stretch;
            UIElement.SetGridColumn(pSc, psi + 1);
            padRow.AddChild(pSc);
        }
        Button padPeg = this.BuildPropertyPegButton(elemId, "Padding", padSrc, curPadding);
        UIElement.SetGridColumn(padPeg, 5);
        padRow.AddChild(padPeg);
        layoutStack.AddChild(padRow);

        // Width & Height Scrubbers + MinWidth & MaxWidth Scrubbers (with Auto Reset)
        float defW = this._xamlAdornerW > 1.0f ? this._xamlAdornerW : 120.0f;
        float defH = this._xamlAdornerH > 1.0f ? this._xamlAdornerH : 36.0f;
        layoutStack.AddChild(this.MakeDualScrubberRow(elemId,
            "W", "Width", defW, 0.0f, 8192.0f, 1.0f, 0,
            "H", "Height", defH, 0.0f, 8192.0f, 1.0f, 0, true));
        layoutStack.AddChild(this.MakeDualScrubberRow(elemId,
            "Mn", "MinWidth", 0.0f, 0.0f, 8192.0f, 1.0f, 0,
            "Mx", "MaxWidth", 400.0f, 0.0f, 16384.0f, 1.0f, 0, true));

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

        if (this._xamlInspParentTag == "Grid") {
            layoutStack.AddChild(this.MakeCompactDualPropRow(elemId, "Row", "Grid.Row", "0", "Col", "Grid.Column", "0"));
            layoutStack.AddChild(this.MakeCompactDualPropRow(elemId, "RSp", "Grid.RowSpan", "1", "CSp", "Grid.ColumnSpan", "1"));
        } else if (this._xamlInspParentTag == "Canvas") {
            layoutStack.AddChild(this.MakeDualScrubberRow(elemId,
                "X", "Canvas.Left", 0.0f, -8192.0f, 8192.0f, 1.0f, 0,
                "Y", "Canvas.Top", 0.0f, -8192.0f, 8192.0f, 1.0f, 0, false));
            layoutStack.AddChild(this.MakeXamlScrubberRow(elemId, "Panel.ZIndex", "Panel.ZIndex", "Z", 0.0f, -1000.0f, 10000.0f, 1.0f, 0, true));
        }
        if (safeTag == "StackPanel" || safeTag == "WrapPanel") {
            string[] oriVals = new string[2];
            oriVals[0] = "Vertical"; oriVals[1] = "Horizontal";
            layoutStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Orient", "Orientation", oriVals, oriVals, "Vertical"));
            layoutStack.AddChild(this.MakeXamlScrubberRow(elemId, "Spacing", "Spacing", "S", 4.0f, 0.0f, 256.0f, 1.0f, 0, true));
        }

        layoutStack.AddChild(this.MakeCompactDualPropRow(elemId, "Rad", "CornerRadius", "0", "Bdr", "BorderThickness", "0"));

        layoutCard.Child = layoutStack;
        this._xamlPropsPanel.AddChild(layoutCard);

        // ====================================================================
        // Card 3: Typography & Content (with FontSize Scrubber Step = 0.5)
        // ====================================================================
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle("Typography & Content"));
        var appCard = this.MakeCtxCardBorder();
        var appStack = new StackPanel();
        appStack.Orientation = Orientation.Vertical;
        appStack.Spacing = 4.0f;

        if (safeTag == "TextBlock" || safeTag == "TextBox") {
            appStack.AddChild(this.MakeBlendPropRow(elemId, "Text", this.FindStagedXamlPropVal("Text", ""), this.FindStagedXamlPropSource("Text")));
        } else if (safeTag == "Button" || safeTag == "CheckBox" || safeTag == "RadioButton" || safeTag == "Label") {
            appStack.AddChild(this.MakeBlendPropRow(elemId, "Content", this.FindStagedXamlPropVal("Content", ""), this.FindStagedXamlPropSource("Content")));
        } else if (safeTag == "Image") {
            appStack.AddChild(this.MakeBlendPropRow(elemId, "Source", this.FindStagedXamlPropVal("Source", ""), this.FindStagedXamlPropSource("Source")));
        } else if (safeTag == "Slider" || safeTag == "ProgressBar") {
            appStack.AddChild(this.MakeXamlScrubberRow(elemId, "Value", "Value", "V", 50.0f, -100000.0f, 100000.0f, 1.0f, 1, false));
            appStack.AddChild(this.MakeDualScrubberRow(elemId,
                "Min", "Minimum", 0.0f, -100000.0f, 100000.0f, 1.0f, 0,
                "Max", "Maximum", 100.0f, -100000.0f, 100000.0f, 1.0f, 0, false));
        }

        string curFs = this.FindStagedXamlPropVal("FontSize", "");
        appStack.AddChild(this.MakeXamlScrubberRow(elemId, "FontSize", "FontSize", "F", 12.0f, 6.0f, 160.0f, 0.5f, 1, true));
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
        // Card 4: Schema-Driven Control-Specific Properties
        // ====================================================================
        if (this._xamlSchemaPropNames != null && this._xamlSchemaPropNames.Length > 0) {
            var schemaRows = new UIElement[0];
            for (int si = 0; si < this._xamlSchemaPropNames.Length; si += 1) {
                string spn = this._xamlSchemaPropNames[si];
                if (this.IsCoreCuratedXamlProp(spn)) { continue; }
                schemaRows.Push(this.BuildSchemaDrivenPropRow(elemId, si));
            }
            if (schemaRows.Length > 0) {
                this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle("<" + safeTag + "> Schema Properties"));
                var schCard = this.MakeCtxCardBorder();
                var schStack = new StackPanel();
                schStack.Orientation = Orientation.Vertical;
                schStack.Spacing = 4.0f;
                for (int r = 0; r < schemaRows.Length; r += 1) {
                    schStack.AddChild(schemaRows[r]);
                }
                schCard.Child = schStack;
                this._xamlPropsPanel.AddChild(schCard);
            }
        }

        // ====================================================================
        // Card 5: Transform, Style & Custom Attribute Adder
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

        if (this._xamlPropNames != null) {
            for (int pi = 0; pi < this._xamlPropNames.Length; pi += 1) {
                if (!this._xamlPropExplicit[pi]) { continue; }
                string pn = this._xamlPropNames[pi];
                if (this.IsCoreCuratedXamlProp(pn)) { continue; }
                bool inSchema = false;
                if (this._xamlSchemaPropNames != null) {
                    for (int si = 0; si < this._xamlSchemaPropNames.Length; si += 1) {
                        if (this._xamlSchemaPropNames[si] == pn) { inSchema = true; break; }
                    }
                }
                if (inSchema) { continue; }
                dataStack.AddChild(this.MakeBlendPropRow(elemId, pn, this._xamlPropVals[pi], this._xamlPropSourceKinds[pi]));
            }
        }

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
