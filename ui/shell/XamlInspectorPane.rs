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
    public bool _xamlDesignDataCardExpanded = false;
    public bool _xamlDesignDataUserToggled = false;
    public bool _xamlDesignDataHasOverrides = false;
    public string _xamlDesignDataScope = "";
    public string[] _xamlDesignDataKeys;
    public string[] _xamlDesignDataKinds;
    public string[] _xamlDesignDataVals;
    public bool[] _xamlDesignDataBound;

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

    public bool _xamlSchemaPropsExpanded = false;
    public bool _xamlTransformCardExpanded = false;
    public bool _xamlTransformCardUserToggled = false;
    public bool _xamlEffectsCardExpanded = false;
    public bool _xamlEffectsCardUserToggled = false;
    public bool _xamlPaddingExpanded4 = false;
    public bool _xamlRadiusExpanded4 = false;
    public bool _xamlBorderExpanded4 = false;
    public bool _xamlScaleUniformLock = true;
    public string _xamlBindSourceKind = "DataContext"; // DataContext | ElementName | RelativeSource
    public string _xamlBindRelSource = "TemplatedParent";
    public string _xamlBindOriginalValue = "";
    public string[] _xamlBindInitialFields;
    public string[] _xamlPropertyElementNames;
    public TextBlock _xamlBindGuardText;
    public string _xamlBindContextType = "";

    public void HostSetXamlBindingContextType(string typeName) {
        this._xamlBindContextType = typeName == null ? "" : typeName;
    }
    public Button _xamlBindApplyButton;

    public void HostSetXamlPropertyElementNames(string names) {
        this._xamlPropertyElementNames = names == null ? new string[0] : names.Split("|");
    }

    public bool XamlPropertyHasObjectSyntax(string prop) {
        if (this._xamlPropertyElementNames == null) { return false; }
        for (int i = 0; i < this._xamlPropertyElementNames.Length; i += 1) {
            if (this._xamlPropertyElementNames[i] == prop) { return true; }
        }
        return false;
    }
    public TextBox _xamlBindElemNameBox;
    public TextBox _xamlBindConverterBox;
    public TextBox _xamlBindConvParamBox;
    public StackPanel _xamlBindElemRowWrap;
    public StackPanel _xamlBindRelRowWrap;
    public Button _btnBindSrcVm;
    public Button _btnBindSrcElem;
    public Button _btnBindSrcRel;
    public Button[] _btnBindRelOpts;
    public UIElement _xamlLastBindAnchor;
    public ContextMenu _activeEnumDropMenu;
    public ColorPicker _cachedSolidColorPicker;
    public int _solidPickerElemId = -1;
    public string _solidPickerProp = "Background";
    public CustomDrawElement _xamlEyedropperOverlay;
    public bool _xamlEyedropperActive = false;
    public bool _xamlEyedropperPressing = false;
    public bool _xamlEyedropperRightPressing = false;
    public string _xamlEyedropperMode = "brush";
    public string _xamlEyedropperHoverHex = "#FF007ACC";
    public float _xamlEyedropperMouseX = -1.0f;
    public float _xamlEyedropperMouseY = -1.0f;
    public Button _btnXamlSolidEye;
    public Button _btnXamlGradEye;

    // Shared lazy Property Peg ContextMenu (rebuilt dynamically per property/type/scope)
    public ContextMenu _xamlPropPegMenu;
    public MenuItem _xamlPegMiTplBind;
    public UIElement _xamlPegAnchor;
    public int _xamlPegElemId = -1;
    public string _xamlPegAttr = "";
    public string _xamlPegVal = "";

    // Recording Banner & Lightweight 3-State Animation Live-Binding Registry
    public Border _xamlInspRecBanner;
    public TextBlock _xamlInspRecBannerText;
    public bool _suppressAnimInspectorSync = false;
    public string[] _animBindProps;
    public int[] _animBindElemIds;
    public int[] _animBindKinds; // 0=TextBox, 1=NumericScrubber, 2=DropdownText, 3=ColorPicker
    public UIElement[] _animBindInputs;
    public Border[] _animBindFrames;
    public Border[] _animBindDiamonds;
    public Border[] _animBindPegBtns;
    public TextBlock[] _animBindDropTexts;
    public string[] _animBindBaseVals;
    public float[] _animBindDefaults;
    public bool[] _animBindIsAuto;
    public bool[] _animBindAllowAutoWord;
    public int[] _animBindDecimals;
    public int[] _animBindBaseSrcKinds;
    public int[] _animBindLastVisualMode;

    // MVVM Data Binding Builder Popup State
    public Popup XamlBindingBuilderPopup;
    public string _xamlBindTargetKind = "xaml";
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
    public Button _btnBindModeDrop;
    public ContextMenu _xamlBindModeMenu;
    public ContextMenu _xamlBrushTargetMenu;
    public ContextMenu _xamlBrushModeMenu;
    public ContextMenu _xamlGradAngleMenu;
    public ContextMenu _xamlResPickMenu;
    public ContextMenu _xamlFontSizeMenu;
    public ContextMenu _xamlFontFamilyMenu;
    public ContextMenu _xamlTransformMenu;
    public ContextMenu _xamlStylePickMenu;
    public ContextMenu _xamlCommandPickMenu;
    public ContextMenu _xamlBrushQuickMenu;
    public ContextMenu _xamlIdMoreMenu;

    // Routed Events Tab State
    public string[] _xamlEventNames;
    public string[] _xamlEventHandlers;
    public int[] _xamlEventLines;
    public string[] _xamlCodeBehindMethodNames;
    public string[] _xamlCodeBehindMethodSigs;
    public int[] _xamlCodeBehindMethodLines;
    public ContextMenu _xamlEventLinkMenu;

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
        this._xamlDesignDataCardExpanded = false;
        this._xamlDesignDataUserToggled = false;
        this._xamlTransformCardExpanded = false;
        this._xamlTransformCardUserToggled = false;
        this._xamlEffectsCardExpanded = false;
        this._xamlEffectsCardUserToggled = false;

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
        this._xamlCodeBehindMethodNames = new string[0];
        this._xamlCodeBehindMethodSigs = new string[0];
        this._xamlCodeBehindMethodLines = new int[0];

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
        this.ClearAnimInspectorBindings();
    }

    public void ClearAnimInspectorBindings() {
        this._suppressAnimInspectorSync = false;
        this._animBindProps = new string[0];
        this._animBindElemIds = new int[0];
        this._animBindKinds = new int[0];
        this._animBindInputs = new UIElement[0];
        this._animBindFrames = new Border[0];
        this._animBindDiamonds = new Border[0];
        this._animBindPegBtns = new Border[0];
        this._animBindDropTexts = new TextBlock[0];
        this._animBindBaseVals = new string[0];
        this._animBindDefaults = new float[0];
        this._animBindIsAuto = new bool[0];
        this._animBindAllowAutoWord = new bool[0];
        this._animBindDecimals = new int[0];
        this._animBindBaseSrcKinds = new int[0];
        this._animBindLastVisualMode = new int[0];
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

    public void HostClearXamlDesignDataFields() {
        this._xamlDesignDataKeys = new string[0];
        this._xamlDesignDataKinds = new string[0];
        this._xamlDesignDataVals = new string[0];
        this._xamlDesignDataBound = new bool[0];
    }

    public void HostAddXamlDesignDataField(string key, string kind, string val, bool isBound) {
        if (this._xamlDesignDataKeys == null) {
            this.HostClearXamlDesignDataFields();
        }
        this._xamlDesignDataKeys.Push(key == null ? "" : key);
        this._xamlDesignDataKinds.Push((kind == null || kind.Length == 0) ? "string" : kind);
        this._xamlDesignDataVals.Push(val == null ? "" : val);
        this._xamlDesignDataBound.Push(isBound);
    }

    public void HostCommitXamlDesignDataFields(bool enabled, string activePreset, bool hasOverrides, string scope) {
        this._xamlDesignDataScope = scope == null ? "" : scope;
        this.HostCheckXamlDataPanelScope(this._xamlDesignDataScope);
        this._xamlSampleDataOn = enabled;
        this._designDataEnabledUi = enabled;
        if (activePreset != null && activePreset.Length > 0) {
            this._activeDesignDataPresetUi = activePreset;
        }
        this._xamlDesignDataHasOverrides = hasOverrides;
        this.RefreshDesignDataPresetButtons();
        this.RefreshXamlSampleDataBadgeVisuals();
    }

    public void RefreshXamlSampleDataBadgeVisuals() {
        string dsSuffix = (this._xamlSampleDatasetName != null && this._xamlSampleDatasetName.Length > 0)
            ? (" — " + this._xamlSampleDatasetName + " (" + EditorMath.IntToStr(this._xamlSampleFieldCount) + " fields)")
            : "";
        if (this._btnXamlSampleDataChip != null) {
            this.ApplyFlatIconToggleVisualWithColor(this._btnXamlSampleDataChip, "database",
                this._xamlSampleDataOn, "Theme.AccentHover", "Theme.TextMuted", 12.0f);
            this._btnXamlSampleDataChip.SetToolTip((this._xamlSampleDataOn ? "d:Data ON" : "d:Data OFF") + dsSuffix + " (Click to toggle Design-Time Sample Data)");
        }
        if (this._xamlSampleDatasetBadge != null) {
            this._xamlSampleDatasetBadge.Text = "";
            this._xamlSampleDatasetBadge.Visibility = Visibility.Collapsed;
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

    public void HostClearXamlCodeBehindMethods() {
        this._xamlCodeBehindMethodNames = new string[0];
        this._xamlCodeBehindMethodSigs = new string[0];
        this._xamlCodeBehindMethodLines = new int[0];
    }

    public void HostAddXamlCodeBehindMethod(string methodName, string signature, int scriptLine1) {
        if (this._xamlCodeBehindMethodNames == null) {
            this.HostClearXamlCodeBehindMethods();
        }
        this._xamlCodeBehindMethodNames.Push(methodName == null ? "" : methodName);
        this._xamlCodeBehindMethodSigs.Push(signature == null ? "()" : signature);
        this._xamlCodeBehindMethodLines.Push(scriptLine1);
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
        if (this._xamlAnimationTarget == "VisualState") {
            return this.EncodePayloadPair("extra.authoringTarget", "VisualState") +
                this.EncodePayloadPair("extra.vsmRecording", "1") +
                this.EncodePayloadPair("extra.vsmGroup", this._xamlActiveVsmGroup) +
                this.EncodePayloadPair("extra.vsmState", this._xamlActiveVsmState) +
                this.EncodePayloadPair("extra.vsmTransitionSec", this._xamlVsmTransitionSec);
        }
        if (this._xamlAnimationTarget == "Storyboard") {
            return this.EncodePayloadPair("extra.authoringTarget", "Storyboard") +
                this.EncodePayloadPair("extra.vsmRecording", "0") +
                this.EncodePayloadPair("extra.sbRecording", "1") +
                this.EncodePayloadPair("extra.sbName", this._xamlSbName) +
                this.EncodePayloadPair("extra.sbTime", this.FormatStoryboardTime(this._xamlSbPlayheadSec));
        }
        return "";
    }

    public void CommitXamlAttrEdit(int elemId, string attrName, string nextVal) {
        if (this._suppressAnimInspectorSync || !this.CanLeaveStoryboardDraft()) { return; }
        string safeVal = nextVal == null ? "" : nextVal;
        string enc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(elemId)) +
                     this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(elemId)) +
                     this.EncodePayloadPair("propPath", attrName) +
                     this.EncodePayloadPair("textPayload", safeVal) +
                     this.BuildVsmRecordingExtraPayload();
        this.DispatchCommand("xaml_set_attr", enc);
        if (this._xamlVsmRecording) {
            this.SyncXamlInspectorPlayheadValues();
        }
    }

    public void RemoveXamlAttrEdit(int elemId, string attrName) {
        if (this._xamlVsmRecording) {
            this.HostShowToast("warning", "Return to Base to reset the local property. Edit animation keys in the timeline.");
            return;
        }
        string enc = this.EncodePayloadPair("entityId", EditorMath.IntToStr(elemId)) +
                     this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(elemId)) +
                     this.EncodePayloadPair("propPath", attrName);
        this.DispatchCommand("xaml_remove_attr", enc);
    }

    public void DrawInspectorCheckerRect(DrawingContext dc, float x, float y, float w, float h, float cell) {
        if (dc == null || w <= 0.5f || h <= 0.5f) { return; }
        uint cDark = ParseUtil.PackArgb(255u, 26u, 30u, 38u);
        uint cLight = ParseUtil.PackArgb(255u, 58u, 66u, 82u);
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

    public void SyncXamlEyedropperButtons() {
        bool brushEyeOn = this._xamlEyedropperActive && this._xamlEyedropperMode == "brush";
        bool gradEyeOn = this._xamlEyedropperActive && this._xamlEyedropperMode == "grad_stop";
        if (this._btnXamlSolidEye != null) {
            this.BindThemeBackground(this._btnXamlSolidEye, brushEyeOn ? "Theme.BgSelected" : "Theme.Transparent");
            this.BindThemeBorder(this._btnXamlSolidEye, brushEyeOn ? "Theme.Accent" : "Theme.Transparent");
            this._btnXamlSolidEye.BorderThickness = new Thickness(brushEyeOn ? 1.0f : 0.0f);
            this.SetPureIconButtonContent(
                this._btnXamlSolidEye,
                "eyedropper",
                brushEyeOn ? "Theme.AccentHover" : "Theme.TextSecondary",
                12.5f);
            this.MarkButtonLocalChrome(this._btnXamlSolidEye);
        }
        if (this._btnXamlGradEye != null) {
            this.BindThemeBackground(this._btnXamlGradEye, gradEyeOn ? "Theme.BgSelected" : "Theme.BgInput");
            this.BindThemeBorder(this._btnXamlGradEye, gradEyeOn ? "Theme.Accent" : "Theme.BorderSubtle");
            this._btnXamlGradEye.BorderThickness = new Thickness(1.0f);
            this.SetPureIconButtonContent(
                this._btnXamlGradEye,
                "eyedropper",
                gradEyeOn ? "Theme.AccentHover" : "Theme.TextSecondary",
                12.0f);
            this.MarkButtonLocalChrome(this._btnXamlGradEye);
        }
    }

    public void HostSetEyedropperHoverColor(string hex) {
        if (hex != null && hex.StartsWith("#") && (hex.Length == 7 || hex.Length == 9)) {
            this._xamlEyedropperHoverHex = hex;
            if (this._xamlEyedropperOverlay != null && this._xamlEyedropperActive) {
                this._xamlEyedropperOverlay.InvalidateDraw();
            }
        }
    }

    public bool IsClickInsideEyedropperTriggerBtn(Button btn, MouseButtonEventArgs e) {
        if (btn == null || e == null || btn.Visibility != Visibility.Visible) { return false; }
        float bw = btn.ActualWidth;
        float bh = btn.ActualHeight;
        if (bw <= 1.0f || bh <= 1.0f) { return false; }
        Point lp = e.GetPosition(btn);
        return lp.X >= -1.0f && lp.X <= bw + 1.0f && lp.Y >= -1.0f && lp.Y <= bh + 1.0f;
    }

    public void EnsureXamlEyedropperOverlayMounted() {
        if (this._xamlEyedropperOverlay != null || this.LayoutRoot == null) { return; }
        var self = this;
        this._xamlEyedropperOverlay = new CustomDrawElement((DrawingContext dc) => {
            self.RenderXamlEyedropperOverlay(dc);
        });
        this._xamlEyedropperOverlay.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._xamlEyedropperOverlay.VerticalAlignment = VerticalAlignment.Stretch;
        this._xamlEyedropperOverlay.Visibility = Visibility.Collapsed;
        this._xamlEyedropperOverlay.Focusable = true;
        this._xamlEyedropperOverlay.Cursor = CursorKind.Crosshair;
        this._xamlEyedropperOverlay.ZIndex = 4850;
        UIElement.SetGridRow(this._xamlEyedropperOverlay, 0);
        UIElement.SetGridRowSpan(this._xamlEyedropperOverlay, 3);

        this._xamlEyedropperOverlay.MouseMove += (object s, MouseEventArgs e) => {
            if (!self._xamlEyedropperActive || e == null) { return; }
            Point pt = e.GetPosition(self);
            self._xamlEyedropperMouseX = pt.X;
            self._xamlEyedropperMouseY = pt.Y;
            string encHov = self.EncodePayloadPair("extra.windowX", self.FloatToStr(pt.X)) +
                            self.EncodePayloadPair("extra.windowY", self.FloatToStr(pt.Y));
            self.DispatchCommand("xaml_eyedropper_hover", encHov);
            if (self._xamlEyedropperOverlay != null) {
                self._xamlEyedropperOverlay.InvalidateDraw();
            }
        };

        this._xamlEyedropperOverlay.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (e != null) { e.Handled = true; }
            if (!self._xamlEyedropperActive || e == null) { return; }
            self._xamlEyedropperPressing = true;
            if (self._xamlEyedropperOverlay != null) {
                self._xamlEyedropperOverlay.CaptureMouse();
            }
            Point pt = e.GetPosition(self);
            self._xamlEyedropperMouseX = pt.X;
            self._xamlEyedropperMouseY = pt.Y;
            string encHov = self.EncodePayloadPair("extra.windowX", self.FloatToStr(pt.X)) +
                            self.EncodePayloadPair("extra.windowY", self.FloatToStr(pt.Y));
            self.DispatchCommand("xaml_eyedropper_hover", encHov);
            if (self._xamlEyedropperOverlay != null) {
                self._xamlEyedropperOverlay.InvalidateDraw();
            }
        };

        this._xamlEyedropperOverlay.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (e != null) { e.Handled = true; }
            if (self._xamlEyedropperOverlay != null) {
                self._xamlEyedropperOverlay.ReleaseMouseCapture();
            }
            bool wasPressing = self._xamlEyedropperPressing;
            self._xamlEyedropperPressing = false;
            if (!self._xamlEyedropperActive || !wasPressing || e == null) {
                if (!self._xamlEyedropperActive && self._xamlEyedropperOverlay != null) {
                    self._xamlEyedropperOverlay.Visibility = Visibility.Collapsed;
                }
                return;
            }
            if (self.IsClickInsideEyedropperTriggerBtn(self._btnXamlSolidEye, e) ||
                self.IsClickInsideEyedropperTriggerBtn(self._btnXamlGradEye, e)) {
                self.CancelXamlColorEyedropper();
                return;
            }
            Point pt = e.GetPosition(self);
            self._xamlEyedropperMouseX = pt.X;
            self._xamlEyedropperMouseY = pt.Y;
            self._xamlEyedropperHoverHex = "";
            string encHov = self.EncodePayloadPair("extra.windowX", self.FloatToStr(pt.X)) +
                            self.EncodePayloadPair("extra.windowY", self.FloatToStr(pt.Y));
            self.DispatchCommand("xaml_eyedropper_hover", encHov);
            string pickedHex = self._xamlEyedropperHoverHex;
            string pickMode = self._xamlEyedropperMode;
            float artX = 0.0f;
            float artY = 0.0f;
            if (self.XamlAdornerCanvas != null) {
                Point apt = e.GetPosition(self.XamlAdornerCanvas);
                artX = self.XamlScreenToArtboardX(apt.X);
                artY = self.XamlScreenToArtboardY(apt.Y);
            }
            self.CancelXamlColorEyedropper();

            if (pickMode == "grad_stop") {
                if (pickedHex != null && pickedHex.StartsWith("#") &&
                    self._xamlGradStopColors != null && self._xamlGradStopColors.Length > 0) {
                    int si = EditorMath.Clampi(self._xamlGradSelectedStop, 0, self._xamlGradStopColors.Length - 1);
                    self._xamlGradStopColors[si] = pickedHex;
                    if (self._xamlGradStopColorPicker != null) {
                        self.ApplyHexToColorPicker(self._xamlGradStopColorPicker, pickedHex, pickedHex);
                    }
                    if (self._xamlGradPreviewBar != null) {
                        self._xamlGradPreviewBar.InvalidateDraw();
                    }
                }
            } else {
                int targetId = self._solidPickerElemId >= 0 ? self._solidPickerElemId : self._xamlCtxSelectedId;
                string brushProp = (self._xamlInspBrushTarget != null && self._xamlInspBrushTarget.Length > 0)
                    ? self._xamlInspBrushTarget
                    : "Background";
                if (pickedHex != null && pickedHex.StartsWith("#")) {
                    if (self._cachedSolidColorPicker != null) {
                        self.ApplyHexToColorPicker(self._cachedSolidColorPicker, pickedHex, pickedHex);
                    }
                    if (targetId >= 0) {
                        self.CommitXamlAttrEdit(targetId, brushProp, pickedHex);
                    }
                } else if (targetId >= 0) {
                    string encEye = self.EncodePayloadPair("xamlClickX", self.FloatToStr(artX)) +
                                    self.EncodePayloadPair("xamlClickY", self.FloatToStr(artY)) +
                                    self.EncodePayloadPair("extra.windowX", self.FloatToStr(pt.X)) +
                                    self.EncodePayloadPair("extra.windowY", self.FloatToStr(pt.Y)) +
                                    self.EncodePayloadPair("propPath", brushProp) +
                                    self.EncodePayloadPair("entityId", EditorMath.IntToStr(targetId)) +
                                    self.BuildVsmRecordingExtraPayload();
                    self.DispatchCommand("xaml_eyedropper_pick", encEye);
                }
            }
        };

        this._xamlEyedropperOverlay.MouseRightButtonDown += (object s, MouseButtonEventArgs e) => {
            if (e != null) { e.Handled = true; }
            if (self._xamlEyedropperActive) {
                self._xamlEyedropperRightPressing = true;
                if (self._xamlEyedropperOverlay != null) {
                    self._xamlEyedropperOverlay.CaptureMouse();
                }
            }
        };

        this._xamlEyedropperOverlay.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
            if (e != null) { e.Handled = true; }
            if (self._xamlEyedropperOverlay != null) {
                self._xamlEyedropperOverlay.ReleaseMouseCapture();
            }
            self._xamlEyedropperRightPressing = false;
            if (self._xamlEyedropperActive) {
                self.CancelXamlColorEyedropper();
            }
        };

        this._xamlEyedropperOverlay.KeyDown += (object s, KeyEventArgs ke) => {
            if (self._xamlEyedropperActive && ke != null && ke.Key == KeyCode.Escape) {
                self.CancelXamlColorEyedropper();
                ke.Handled = true;
            }
        };

        this.LayoutRoot.AddChild(this._xamlEyedropperOverlay);
    }

    public void StartXamlColorEyedropper(string targetMode) {
        this.EnsureXamlEyedropperOverlayMounted();
        string safeMode = (targetMode != null && targetMode.Length > 0) ? targetMode : "brush";
        if (this._xamlEyedropperActive && this._xamlEyedropperMode == safeMode) {
            this.CancelXamlColorEyedropper();
            return;
        }
        if (this._xamlEyedropperOverlay != null) {
            this._xamlEyedropperOverlay.Visibility = Visibility.Collapsed;
        }
        this.DispatchCommand("xaml_eyedropper_begin", "");
        this._xamlEyedropperActive = true;
        this._xamlEyedropperMode = safeMode;
        if (this._xamlEyedropperHoverHex == null || !this._xamlEyedropperHoverHex.StartsWith("#")) {
            this._xamlEyedropperHoverHex = "#FF007ACC";
        }
        if (this._xamlActiveTool != "eyedropper") {
            this._xamlActiveTool = "eyedropper";
            this.SyncXamlToolStripVisualsOnly();
        }
        this.SyncXamlEyedropperButtons();
        if (this._xamlEyedropperOverlay != null) {
            this._xamlEyedropperOverlay.Visibility = Visibility.Visible;
            this._xamlEyedropperOverlay.Focus();
            this._xamlEyedropperOverlay.InvalidateDraw();
        }
        if (this.StatusText != null) {
            this.StatusText.Text = this.BpLoc(
                "StatusEyedropperHint",
                "Color Eyedropper — Click anywhere to pick color · Right-click or Esc to cancel",
                "吸管取色模式 — 点击窗口任意像素拾取颜色 · 右键或 Esc 取消");
        }
    }

    public void CancelXamlColorEyedropper() {
        this._xamlEyedropperActive = false;
        this._xamlEyedropperPressing = false;
        this._xamlEyedropperRightPressing = false;
        if (this._xamlEyedropperOverlay != null) {
            this._xamlEyedropperOverlay.ReleaseMouseCapture();
            this._xamlEyedropperOverlay.Visibility = Visibility.Collapsed;
        }
        if (this._xamlActiveTool == "eyedropper") {
            this._xamlActiveTool = "select";
            this.SyncXamlToolStripVisualsOnly();
        }
        this.SyncXamlEyedropperButtons();
        this.RefreshStatusBarForActiveContext();
    }

    public void RenderXamlEyedropperOverlay(DrawingContext dc) {
        if (dc == null || !this._xamlEyedropperActive || this._xamlEyedropperOverlay == null) { return; }
        float w = this._xamlEyedropperOverlay.ActualWidth > 10.0f ? this._xamlEyedropperOverlay.ActualWidth : 1280.0f;
        float h = this._xamlEyedropperOverlay.ActualHeight > 10.0f ? this._xamlEyedropperOverlay.ActualHeight : 720.0f;
        // 1/255 alpha layer guarantees full-window pointer hit-testing
        dc.FillRect(0.0f, 0.0f, w, h, ParseUtil.PackArgb(1u, 0u, 0u, 0u), -1);

        float mx = this._xamlEyedropperMouseX;
        float my = this._xamlEyedropperMouseY;
        if (mx < 0.0f || my < 0.0f) { return; }

        string hx = (this._xamlEyedropperHoverHex != null && this._xamlEyedropperHoverHex.StartsWith("#"))
            ? this._xamlEyedropperHoverHex
            : "#FF007ACC";
        uint sampCol = ParseUtil.ParseHexColor(hx, 0u);
        if (sampCol == 0u) { sampCol = ParseUtil.PackArgb(255u, 0u, 122u, 204u); }
        uint darkRing = ParseUtil.PackArgb(230u, 12u, 14u, 20u);
        uint whiteRing = ParseUtil.PackArgb(250u, 255u, 255u, 255u);

        // Dual-contrast precision sampling ring + crosshair with open center aperture
        dc.StrokeEllipse(mx, my, 11.0f, 11.0f, darkRing, 3.0f);
        dc.StrokeEllipse(mx, my, 11.0f, 11.0f, sampCol, 1.8f);
        dc.StrokeEllipse(mx, my, 9.2f, 9.2f, whiteRing, 1.0f);
        dc.DrawLine(mx - 15.0f, my, mx - 4.0f, my, darkRing, 2.2f);
        dc.DrawLine(mx + 4.0f, my, mx + 15.0f, my, darkRing, 2.2f);
        dc.DrawLine(mx, my - 15.0f, mx, my - 4.0f, darkRing, 2.2f);
        dc.DrawLine(mx, my + 4.0f, mx, my + 15.0f, darkRing, 2.2f);
        dc.DrawLine(mx - 14.5f, my, mx - 4.0f, my, whiteRing, 1.0f);
        dc.DrawLine(mx + 4.0f, my, mx + 14.5f, my, whiteRing, 1.0f);
        dc.DrawLine(mx, my - 14.5f, mx, my - 4.0f, whiteRing, 1.0f);
        dc.DrawLine(mx, my + 4.0f, mx, my + 14.5f, whiteRing, 1.0f);

        // Offset live color swatch + hex pill badge
        float pillW = 98.0f;
        float pillH = 24.0f;
        float px = (mx + 18.0f + pillW <= w - 6.0f) ? (mx + 18.0f) : (mx - 18.0f - pillW);
        float py = (my + 18.0f + pillH <= h - 6.0f) ? (my + 18.0f) : (my - 18.0f - pillH);
        dc.FillRoundedRect(px, py, pillW, pillH, 5.0f, 5.0f, ParseUtil.PackArgb(242u, 22u, 25u, 32u), -1);
        dc.StrokeRoundedRect(px, py, pillW, pillH, 5.0f, 5.0f, ParseUtil.PackArgb(215u, 71u, 77u, 92u), 1.0f);
        dc.FillRoundedRect(px + 5.0f, py + 5.0f, 14.0f, 14.0f, 3.0f, 3.0f, sampCol, -1);
        dc.StrokeRoundedRect(px + 5.0f, py + 5.0f, 14.0f, 14.0f, 3.0f, 3.0f, whiteRing, 1.0f);
        string dispHex = hx.Length == 9 && hx.StartsWith("#FF") ? ("#" + hx.Substring(3, 6)) : hx;
        dc.DrawText(
            dispHex,
            px + 24.0f, py, pillW - 28.0f, pillH,
            "JetBrains Mono, Cascadia Mono, Consolas",
            10.5f,
            ParseUtil.PackArgb(255u, 236u, 238u, 242u),
            HorizontalAlignment.Left,
            VerticalAlignment.Center);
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
        titleTb.FontSize = 12.5f;
        titleTb.FontWeight = "Bold";
        this.BindThemeForeground(titleTb, "Theme.AccentHover");
        titleTb.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(titleTb, 0);

        var btnClose = this.MakeIconButton("close", "Close Binding Builder (Esc)", "Theme.BgInput", "Theme.TextMuted", "");
        btnClose.Width = 22.0f;
        btnClose.Height = 22.0f;
        this.SetPureIconButtonContent(btnClose, "close", "Theme.TextMuted", 10.5f);
        this.MarkButtonLocalChrome(btnClose);
        btnClose.Click += (object s, RoutedEventArgs e) => {
            self.XamlBindingBuilderPopup.IsOpen = false;
        };
        UIElement.SetGridColumn(btnClose, 1);
        hdrRow.AddChild(titleTb);
        hdrRow.AddChild(btnClose);
        col.AddChild(hdrRow);

        // Source Scope Pills: [DataContext | ElementName | RelativeSource]
        var srcTabRow = new Grid();
        srcTabRow.SetColumnDefinitions("*,*,*");
        srcTabRow.ColumnSpacing = 3.0f;
        this._btnBindSrcVm = this.MakeTinyButton("MVVM", "Bind to DataContext ViewModel", "Theme.BgToggleActive", "Theme.TextPrimary", "");
        this._btnBindSrcElem = this.MakeTinyButton("Element", "Bind to Named Sibling Element (ElementName)", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnBindSrcRel = this.MakeTinyButton("Relative", "Bind via RelativeSource (TemplatedParent / Self)", "Theme.Transparent", "Theme.TextMuted", "");
        this._btnBindSrcVm.Height = 21.0f; this._btnBindSrcElem.Height = 21.0f; this._btnBindSrcRel.Height = 21.0f;
        this.StyleRestrainedTogglePill(this._btnBindSrcVm, true, true);
        this.StyleRestrainedTogglePill(this._btnBindSrcElem, false, true);
        this.StyleRestrainedTogglePill(this._btnBindSrcRel, false, true);
        UIElement.SetGridColumn(this._btnBindSrcVm, 0);
        UIElement.SetGridColumn(this._btnBindSrcElem, 1);
        UIElement.SetGridColumn(this._btnBindSrcRel, 2);
        this._btnBindSrcVm.Click += (object s, RoutedEventArgs e) => { self.SelectXamlBindSourceTab("DataContext"); };
        this._btnBindSrcElem.Click += (object s, RoutedEventArgs e) => { self.SelectXamlBindSourceTab("ElementName"); };
        this._btnBindSrcRel.Click += (object s, RoutedEventArgs e) => { self.SelectXamlBindSourceTab("RelativeSource"); };
        srcTabRow.AddChild(this._btnBindSrcVm);
        srcTabRow.AddChild(this._btnBindSrcElem);
        srcTabRow.AddChild(this._btnBindSrcRel);
        col.AddChild(srcTabRow);

        // ElementName Picker + Artboard Eyedropper Row
        this._xamlBindElemRowWrap = new StackPanel();
        this._xamlBindElemRowWrap.Orientation = Orientation.Vertical;
        this._xamlBindElemRowWrap.Visibility = Visibility.Collapsed;
        var elemPickRow = new Grid();
        elemPickRow.SetColumnDefinitions("66,*,24");
        elemPickRow.ColumnSpacing = 4.0f;
        var elLbl = new TextBlock("Element");
        elLbl.FontSize = 11.5f;
        elLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(elLbl, "Theme.AccentHover");
        this._xamlBindElemNameBox = this.MakeCompactXamlTextBox("", "Target x:Name...", 11.5f);
        var btnPickEl = this.MakeIconButton("eyedropper", "Pick Target Control on Artboard", "Theme.BgInput", "Theme.AccentHover", "");
        btnPickEl.Width = 24.0f; btnPickEl.Height = 24.0f;
        this.MarkButtonLocalChrome(btnPickEl);
        btnPickEl.Click += (object s, RoutedEventArgs e) => {
            self.XamlBindingBuilderPopup.IsOpen = false;
            self.SelectXamlModalTool("pick_element_name");
        };
        UIElement.SetGridColumn(elLbl, 0);
        UIElement.SetGridColumn(this._xamlBindElemNameBox, 1);
        UIElement.SetGridColumn(btnPickEl, 2);
        elemPickRow.AddChild(elLbl);
        elemPickRow.AddChild(this._xamlBindElemNameBox);
        elemPickRow.AddChild(btnPickEl);
        this._xamlBindElemRowWrap.AddChild(elemPickRow);
        col.AddChild(this._xamlBindElemRowWrap);

        // RelativeSource Selector Row
        this._xamlBindRelRowWrap = new StackPanel();
        this._xamlBindRelRowWrap.Orientation = Orientation.Horizontal;
        this._xamlBindRelRowWrap.Spacing = 4.0f;
        this._xamlBindRelRowWrap.Visibility = Visibility.Collapsed;
        string[] relOpts = new string[3];
        relOpts[0] = "TemplatedParent"; relOpts[1] = "Self"; relOpts[2] = "PreviousData";
        this._btnBindRelOpts = new Button[3];
        for (int ri = 0; ri < 3; ri += 1) {
            string capRel = relOpts[ri];
            var rb = this.MakeTinyButton(capRel, "RelativeSource=" + capRel, "Theme.BgInput", "Theme.TextSecondary", "");
            rb.Height = 21.0f;
            this.MarkButtonLocalChrome(rb);
            rb.Click += (object s, RoutedEventArgs e) => {
                self._xamlBindRelSource = capRel;
                self.RefreshXamlBindRelSourceButtons();
            };
            this._btnBindRelOpts[ri] = rb;
            this._xamlBindRelRowWrap.AddChild(rb);
        }
        col.AddChild(this._xamlBindRelRowWrap);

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
        pathLbl.FontSize = 12.0f;
        pathLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(pathLbl, "Theme.TextSecondary");
        this._xamlBindPathBox = this.MakeCompactXamlTextBox("", "HealthRatio / BoostCommand", 12.0f);
        UIElement.SetGridColumn(pathLbl, 0);
        UIElement.SetGridColumn(this._xamlBindPathBox, 1);
        pathRow.AddChild(pathLbl);
        pathRow.AddChild(this._xamlBindPathBox);
        col.AddChild(pathRow);

        // Mode Row: Compact Dropdown (OneWay / TwoWay / OneTime)
        var modeRow = new Grid();
        modeRow.SetColumnDefinitions("66,*");
        modeRow.ColumnSpacing = 4.0f;
        var modeLbl = new TextBlock("Mode");
        modeLbl.FontSize = 12.0f;
        modeLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(modeLbl, "Theme.TextSecondary");
        UIElement.SetGridColumn(modeLbl, 0);

        this._btnBindModeDrop = this.MakeDropdownButton("OneWay", "Select Binding Mode", "Theme.BgInput", "Theme.TextPrimary");
        this._btnBindModeDrop.Height = 24.0f;
        this._btnBindModeDrop.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._btnBindModeDrop.HorizontalContentAlignment = HorizontalAlignment.Stretch;
        this._btnBindModeDrop.Padding = new Thickness(6.0f, 1.0f, 5.0f, 1.0f);
        this.SetDropdownButtonLabel(this._btnBindModeDrop, "OneWay", "Theme.TextPrimary");
        this.MarkButtonLocalChrome(this._btnBindModeDrop);
        this._btnBindModeDrop.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlBindModeMenu != null && self._xamlBindModeMenu.IsOpen &&
                self.IsSameElement(self._xamlBindModeMenu.PlacementTarget, self._btnBindModeDrop)) {
                self._xamlBindModeMenu.IsOpen = false;
                return;
            }
            if (self._xamlBindModeMenu == null) {
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                string[] bms = new string[5];
                bms[0] = "Default"; bms[1] = "OneWay"; bms[2] = "TwoWay";
                bms[3] = "OneTime"; bms[4] = "OneWayToSource";
                for (int mi = 0; mi < bms.Length; mi += 1) {
                    string capM = bms[mi];
                    var item = new MenuItem(capM);
                    item.Click += (object s2, RoutedEventArgs e2) => { self.SelectXamlBindMode(capM); };
                    cm.AddItem(item);
                }
                self._xamlBindModeMenu = cm;
            }
            self._xamlBindModeMenu.PlacementTarget = self._btnBindModeDrop;
            self._xamlBindModeMenu.IsOpen = true;
        };
        UIElement.SetGridColumn(this._btnBindModeDrop, 1);
        modeRow.AddChild(modeLbl);
        modeRow.AddChild(this._btnBindModeDrop);
        col.AddChild(modeRow);

        // FallbackValue Row
        var fbRow = new Grid();
        fbRow.SetColumnDefinitions("66,*");
        fbRow.ColumnSpacing = 4.0f;
        var fbLbl = new TextBlock("Fallback");
        fbLbl.FontSize = 12.0f;
        fbLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(fbLbl, "Theme.TextMuted");
        this._xamlBindFallbackBox = this.MakeCompactXamlTextBox("", "Optional FallbackValue", 12.0f);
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
        fmtLbl.FontSize = 12.0f;
        fmtLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(fmtLbl, "Theme.TextMuted");
        this._xamlBindFormatBox = this.MakeCompactXamlTextBox("", "Optional {0:F0}%", 12.0f);
        UIElement.SetGridColumn(fmtLbl, 0);
        UIElement.SetGridColumn(this._xamlBindFormatBox, 1);
        fmtRow.AddChild(fmtLbl);
        fmtRow.AddChild(this._xamlBindFormatBox);
        col.AddChild(fmtRow);

        // Converter & Parameter Row
        var convRow = new Grid();
        convRow.SetColumnDefinitions("66,*,58");
        convRow.ColumnSpacing = 4.0f;
        var convLbl = new TextBlock("Converter");
        convLbl.FontSize = 11.5f;
        convLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(convLbl, "Theme.TextMuted");
        this._xamlBindConverterBox = this.MakeCompactXamlTextBox("", "BoolToVis...", 11.0f);
        this._xamlBindConvParamBox = this.MakeCompactXamlTextBox("", "Param", 11.0f);
        UIElement.SetGridColumn(convLbl, 0);
        UIElement.SetGridColumn(this._xamlBindConverterBox, 1);
        UIElement.SetGridColumn(this._xamlBindConvParamBox, 2);
        convRow.AddChild(convLbl);
        convRow.AddChild(this._xamlBindConverterBox);
        convRow.AddChild(this._xamlBindConvParamBox);
        col.AddChild(convRow);

        this._xamlBindGuardText = new TextBlock("");
        this._xamlBindGuardText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._xamlBindGuardText, "Theme.TextMuted");
        col.AddChild(this._xamlBindGuardText);
        var btnApply = this.MakeInspectorActionButton("apply", "Apply Binding", "Write {Binding ...} Markup Extension", "Theme.Accent", "Theme.TextOnAccent", "");
        this._xamlBindApplyButton = btnApply;
        btnApply.Height = 24.0f;
        this.MarkButtonLocalChrome(btnApply);
        btnApply.Click += (object s, RoutedEventArgs e) => {
            string path = self._xamlBindPathBox != null && self._xamlBindPathBox.Text != null ? self._xamlBindPathBox.Text.Trim() : "";
            if (path.Length == 0 && self._xamlBindTargetKind != "xaml") { return; }
            string fb = self._xamlBindFallbackBox != null && self._xamlBindFallbackBox.Text != null ? self._xamlBindFallbackBox.Text.Trim() : "";
            string sf = self._xamlBindFormatBox != null && self._xamlBindFormatBox.Text != null ? self._xamlBindFormatBox.Text.Trim() : "";
            string elNm = (self._xamlBindSourceKind == "ElementName" && self._xamlBindElemNameBox != null && self._xamlBindElemNameBox.Text != null)
                ? self._xamlBindElemNameBox.Text.Trim() : "";
            string relSrc = (self._xamlBindSourceKind == "RelativeSource") ? self._xamlBindRelSource : "";
            string conv = (self._xamlBindConverterBox != null && self._xamlBindConverterBox.Text != null) ? self._xamlBindConverterBox.Text.Trim() : "";
            string convP = (self._xamlBindConvParamBox != null && self._xamlBindConvParamBox.Text != null) ? self._xamlBindConvParamBox.Text.Trim() : "";
            if (self._xamlBindTargetKind == "entity_ui") {
                string encEnt = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlBindTargetElemId)) +
                                self.EncodePayloadPair("propPath", self._xamlBindTargetProp) +
                                self.EncodePayloadPair("textPayload", path);
                self.DispatchCommand("entity_bind_ui_prop", encEnt);
                self.XamlBindingBuilderPopup.IsOpen = false;
                return;
            }
            if (self._xamlBindTargetKind == "motion_input") {
                string encMot = self.EncodePayloadPair("extra.inputIndex", EditorMath.IntToStr(self._xamlBindTargetElemId)) +
                                self.EncodePayloadPair("propPath", self._xamlBindTargetProp) +
                                self.EncodePayloadPair("textPayload", path) +
                                self.EncodePayloadPair("extra.path", path);
                self.DispatchCommand("motion_set_input_binding", encMot);
                self.XamlBindingBuilderPopup.IsOpen = false;
                return;
            }
            if (self._xamlBindSourceKind == "ElementName" && elNm.Length == 0) {
                self._xamlBindGuardText.Text = "Enter the source element name.";
                return;
            }
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(self._xamlBindTargetElemId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(self._xamlBindTargetElemId)) +
                         self.EncodePayloadPair("propPath", self._xamlBindTargetProp) +
                         self.EncodePayloadPair("extra.bindingPatch", "true") +
                         self.EncodePayloadPair("extra.originalBinding", self._xamlBindOriginalValue);
            string[] now = self.CaptureXamlBindingFields(path, fb, sf, elNm, relSrc, conv, convP);
            string[] fieldNames = new string[9];
            fieldNames[0] = "path"; fieldNames[1] = "mode"; fieldNames[2] = "fallbackValue";
            fieldNames[3] = "stringFormat"; fieldNames[4] = "elementName"; fieldNames[5] = "relativeSource";
            fieldNames[6] = "converter"; fieldNames[7] = "converterParam"; fieldNames[8] = "sourceKind";
            for (int i = 0; i < fieldNames.Length; i += 1) {
                if (self._xamlBindInitialFields == null || now[i] != self._xamlBindInitialFields[i]) {
                    enc += self.EncodePayloadPair("extra." + fieldNames[i], now[i]);
                }
            }
            self.DispatchCommand("xaml_apply_binding", enc);
            self.XamlBindingBuilderPopup.IsOpen = false;
        };
        col.AddChild(btnApply);

        card.Child = col;
        this.XamlBindingBuilderPopup.Child = card;
    }

    public string[] CaptureXamlBindingFields(string path, string fb, string sf, string el, string rel, string conv, string param) {
        string[] fields = new string[9];
        fields[0] = path; fields[1] = this._xamlBindMode; fields[2] = fb;
        fields[3] = sf; fields[4] = el; fields[5] = rel;
        fields[6] = conv; fields[7] = param; fields[8] = this._xamlBindSourceKind;
        return fields;
    }

    public void RefreshXamlBindRelSourceButtons() {
        if (this._btnBindRelOpts == null) { return; }
        string[] relOpts = new string[3];
        relOpts[0] = "TemplatedParent"; relOpts[1] = "Self"; relOpts[2] = "PreviousData";
        for (int i = 0; i < 3 && i < this._btnBindRelOpts.Length; i += 1) {
            Button rb = this._btnBindRelOpts[i];
            if (rb != null) {
                this.StyleRestrainedTogglePill(rb, this._xamlBindRelSource == relOpts[i], true);
            }
        }
    }

    public void SelectXamlBindSourceTab(string srcKind) {
        this._xamlBindSourceKind = (srcKind == null || srcKind.Length == 0) ? "DataContext" : srcKind;
        bool isVm = (this._xamlBindSourceKind == "DataContext");
        this.RebuildXamlBindingCandidatesList();
        bool isEl = (this._xamlBindSourceKind == "ElementName");
        bool isRel = (this._xamlBindSourceKind == "RelativeSource");
        if (this._btnBindSrcVm != null) { this.StyleRestrainedTogglePill(this._btnBindSrcVm, isVm, true); }
        if (this._btnBindSrcElem != null) { this.StyleRestrainedTogglePill(this._btnBindSrcElem, isEl, true); }
        if (this._btnBindSrcRel != null) { this.StyleRestrainedTogglePill(this._btnBindSrcRel, isRel, true); }
        if (this._xamlBindElemRowWrap != null) { this._xamlBindElemRowWrap.Visibility = isEl ? Visibility.Visible : Visibility.Collapsed; }
        if (this._xamlBindRelRowWrap != null) {
            this._xamlBindRelRowWrap.Visibility = isRel ? Visibility.Visible : Visibility.Collapsed;
            if (isRel) { this.RefreshXamlBindRelSourceButtons(); }
        }
    }

    public void ApplyPickedElementNameToBindingBuilder(string pickedName) {
        this.EnsureXamlBindingBuilderPopup();
        this.SelectXamlBindSourceTab("ElementName");
        if (this._xamlBindElemNameBox != null) {
            this._xamlBindElemNameBox.Text = pickedName == null ? "" : pickedName;
        }
        if (this.XamlBindingBuilderPopup != null) {
            this.XamlBindingBuilderPopup.PlacementTarget = this._xamlLastBindAnchor != null ? this._xamlLastBindAnchor : this._xamlCtxPanel;
            this.XamlBindingBuilderPopup.IsOpen = true;
        }
    }

    public void SelectXamlBindMode(string mode) {
        this._xamlBindMode = (mode == null || mode.Length == 0) ? "Default" : mode;
        if (this._btnBindModeDrop != null) {
            this.SetDropdownButtonLabel(this._btnBindModeDrop, this._xamlBindMode, "Theme.TextPrimary");
        }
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
        if (this._xamlBindSourceKind != "DataContext") { return; }
        var self = this;
        string contextType = this._xamlBindTargetKind == "xaml" ? this._xamlBindContextType : "";
        if (this._xamlBindTargetKind == "xaml") {
            var scope = new TextBlock(contextType.Length > 0 ? "DataContext: " + contextType
                : "Unknown DataContext. Project-wide suggestions only.");
            scope.FontSize = 10.5f;
            scope.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(scope, "Theme.TextMuted");
            this._xamlBindCandidatesPanel.AddChild(scope);
        }
        string flt = (this._xamlBindFilterBox != null && this._xamlBindFilterBox.Text != null)
            ? this._xamlBindFilterBox.Text.Trim().ToLower()
            : "";

        int total = this._xamlBindMemberNames != null ? this._xamlBindMemberNames.Length : 0;
        int shown = 0;

        // 0. Surface active Design Data (Sample JSON) fields first so designers can bind without C# ViewModels!
        if (this._xamlDataPanelNames != null && this._xamlDataPanelNames.Length > 1) {
            bool addedDataHdr = false;
            for (int di = 1; di < this._xamlDataPanelNames.Length; di += 1) {
                string dk = this._xamlDataPanelKinds[di];
                if (dk == "Object" || dk == "Null") { continue; }
                string dPath = this.BuildXamlDataPanelBindingPath(di);
                if (dPath.Length == 0) { continue; }
                string dVal = this._xamlDataPanelValues[di];
                if (flt.Length > 0 && !(dPath + " " + dk + " " + dVal).ToLower().Contains(flt)) { continue; }
                if (!addedDataHdr) {
                    var dh = new TextBlock("DESIGN DATA (SAMPLE JSON)");
                    dh.FontSize = 10.0f;
                    dh.FontWeight = "SemiBold";
                    this.BindThemeForeground(dh, "Theme.Success");
                    this._xamlBindCandidatesPanel.AddChild(dh);
                    addedDataHdr = true;
                }
                string capDPath = dPath;
                string shortV = dVal.Length > 18 ? (dVal.Substring(0, 18) + "…") : dVal;
                var dBtn = new Button();
                var dRow = new StackPanel();
                dRow.Orientation = Orientation.Horizontal;
                dRow.Spacing = 5.0f;
                dRow.VerticalAlignment = VerticalAlignment.Center;
                dRow.IsHitTestVisible = false;
                dRow.AddChild(this.MakeVectorIcon("sym_prop", 11.5f, "Theme.Success"));
                var dLbl = new TextBlock(dPath + " : " + dk + (shortV.Length > 0 ? ("  (" + shortV + ")") : ""));
                dLbl.FontSize = 11.5f;
                dLbl.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(dLbl, "Theme.TextPrimary");
                dRow.AddChild(dLbl);
                dBtn.SetContent(dRow);
                dBtn.Height = 24.0f;
                dBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
                dBtn.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
                dBtn.CornerRadius = new CornerRadius(3.0f);
                dBtn.BorderThickness = new Thickness(1.0f);
                this.BindThemeBackground(dBtn, "Theme.BgInput");
                this.BindThemeBorder(dBtn, "Theme.BorderSubtle");
                this.MarkButtonLocalChrome(dBtn);
                dBtn.Click += (object s, RoutedEventArgs e) => {
                    if (self._xamlBindPathBox != null) {
                        self._xamlBindPathBox.Text = capDPath;
                    }
                };
                this._xamlBindCandidatesPanel.AddChild(dBtn);
                shown += 1;
            }
        }

        for (int i = 0; i < total; i += 1) {
            string vmCls = this._xamlBindVmClasses[i];
            if (contextType.Length > 0 && vmCls != contextType) { continue; }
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
            var itemRow = new StackPanel();
            itemRow.Orientation = Orientation.Horizontal;
            itemRow.Spacing = 5.0f;
            itemRow.VerticalAlignment = VerticalAlignment.Center;
            itemRow.IsHitTestVisible = false;
            itemRow.AddChild(this.MakeVectorIcon(isCmd ? "bolt" : "sym_prop", 11.5f, isCmd ? "Theme.Warning" : "Theme.AccentHover"));
            var itemLbl = new TextBlock(vmCls + "." + mName + " : " + vType);
            itemLbl.FontSize = 11.5f;
            itemLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(itemLbl, isCmd ? "Theme.Warning" : "Theme.TextPrimary");
            itemRow.AddChild(itemLbl);
            itemBtn.SetContent(itemRow);
            itemBtn.Height = 24.0f;
            itemBtn.FontSize = 11.5f;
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
                ? "No ViewModel or Design Data fields loaded yet — open the Data tab to add fields or type any Binding Path below."
                : "No matching members. Enter a binding path below.");
            hint.FontSize = 11.5f;
            hint.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(hint, "Theme.TextMuted");
            this._xamlBindCandidatesPanel.AddChild(hint);
            var openDataBtn = this.MakeTinyButton("+ Open Design Data Tab", "Author sample fields and drag/bind them to controls", "Theme.AccentSubtle", "Theme.AccentHover", "");
            openDataBtn.Height = 22.0f;
            openDataBtn.Click += (object s, RoutedEventArgs e) => {
                if (self.XamlBindingBuilderPopup != null) { self.XamlBindingBuilderPopup.IsOpen = false; }
                self.OpenDockedXamlDataTab();
            };
            this._xamlBindCandidatesPanel.AddChild(openDataBtn);
        }
    }

    public void OpenXamlBindingBuilderPopup(UIElement anchor, int elemId, string attrName, string curVal) {
        if (this._xamlVsmRecording) {
            this.HostShowToast("warning", "Return to Base to change the element's bindings.");
            return;
        }
        this.OpenCustomBindingBuilderPopup(anchor, "xaml", elemId, attrName, curVal);
    }

    public string[] SplitBindingMarkupClauses(string body) {
        var clauses = new string[0];
        if (body == null || body.Length == 0) { return clauses; }
        int braceDepth = 0;
        int indexDepth = 0;
        string quoteChar = "";
        int segStart = 0;
        for (int i = 0; i < body.Length; i += 1) {
            string ch = body.Substring(i, 1);
            if (quoteChar.Length > 0) {
                if (ch == "\\" && i + 1 < body.Length) { i += 1; }
                else if (ch == quoteChar) { quoteChar = ""; }
            } else if (ch == "'" || ch == "\"") {
                quoteChar = ch;
            } else if (ch == "{") {
                braceDepth += 1;
            } else if (ch == "}") {
                if (braceDepth > 0) { braceDepth -= 1; }
            } else if (ch == "[") {
                indexDepth += 1;
            } else if (ch == "]") {
                if (indexDepth > 0) { indexDepth -= 1; }
            } else if (ch == "," && braceDepth == 0 && indexDepth == 0) {
                clauses.Push(body.Substring(segStart, i - segStart).Trim());
                segStart = i + 1;
            }
        }
        clauses.Push(body.Substring(segStart).Trim());
        return clauses;
    }

    public string UnquoteBindingClauseVal(string raw) {
        if (raw == null) { return ""; }
        string s = raw.Trim();
        if (s.Length >= 2) {
            string f = s.Substring(0, 1);
            string b = s.Substring(s.Length - 1, 1);
            if ((f == "'" && b == "'") || (f == "\"" && b == "\"")) {
                s = s.Substring(1, s.Length - 2);
            }
        }
        return s;
    }

    public void OpenCustomBindingBuilderPopup(UIElement anchor, string targetKind, int targetId, string propName, string curVal) {
        this.EnsureXamlBindingBuilderPopup();
        string resolvedKind = (targetKind != null && targetKind.Length > 0) ? targetKind : "xaml";
        UIElement resolvedAnchor = anchor != null ? anchor : this._xamlCtxPanel;
        this._xamlLastBindAnchor = resolvedAnchor;
        if (this.XamlBindingBuilderPopup.IsOpen &&
            this.IsSameElement(this.XamlBindingBuilderPopup.PlacementTarget, resolvedAnchor) &&
            this._xamlBindTargetKind == resolvedKind &&
            this._xamlBindTargetElemId == targetId && this._xamlBindTargetProp == (propName == null ? "" : propName)) {
            this.XamlBindingBuilderPopup.IsOpen = false;
            return;
        }
        this._xamlBindTargetKind = resolvedKind;
        this._xamlBindTargetElemId = targetId;
        this._xamlBindTargetProp = propName == null ? "" : propName;

        this._xamlBindOriginalValue = curVal == null ? "" : curVal;
        string initPath = resolvedKind == "xaml" ? "" : this._xamlBindTargetProp;
        string initMode = "Default";
        string initFb = "";
        string initFmt = "";
        string initSrcKind = "DataContext";
        string initElemName = "";
        string initRelSrc = "TemplatedParent";
        string initConv = "";
        string initConvParam = "";

        string trimmedBinding = this._xamlBindOriginalValue.Trim();
        bool simpleBinding = trimmedBinding == "{Binding}" || trimmedBinding.StartsWith("{Binding ") ||
            trimmedBinding.StartsWith("{Binding\t") || trimmedBinding.StartsWith("{Binding\n");
        if (simpleBinding && trimmedBinding.EndsWith("}")) {
            string inner = trimmedBinding.Substring(8);
            if (inner.EndsWith("}")) { inner = inner.Substring(0, inner.Length - 1); }
            string[] clauses = this.SplitBindingMarkupClauses(inner.Trim());
            for (int ci = 0; ci < clauses.Length; ci += 1) {
                string cl = clauses[ci];
                if (cl.Length == 0) { continue; }
                int eqIdx = -1;
                int bd = 0;
                string qc = "";
                for (int k = 0; k < cl.Length; k += 1) {
                    string c = cl.Substring(k, 1);
                    if (qc.Length > 0) {
                        if (c == qc) { qc = ""; }
                    } else if (c == "'" || c == "\"") {
                        qc = c;
                    } else if (c == "{") {
                        bd += 1;
                    } else if (c == "}" && bd > 0) {
                        bd -= 1;
                    } else if (c == "=" && bd == 0) {
                        eqIdx = k;
                        break;
                    }
                }
                if (eqIdx < 0) {
                    if (ci == 0) {
                        initPath = this.UnquoteBindingClauseVal(cl);
                    }
                    continue;
                }
                string kName = cl.Substring(0, eqIdx).Trim();
                string kVal = this.UnquoteBindingClauseVal(cl.Substring(eqIdx + 1));
                if (kName == "Path") {
                    initPath = kVal;
                } else if (kName == "Mode") {
                    initMode = kVal;
                } else if (kName == "FallbackValue") {
                    initFb = kVal;
                } else if (kName == "StringFormat") {
                    if (kVal.Length >= 2 && kVal.Substring(0, 2) == "{}") {
                        kVal = kVal.Substring(2);
                    }
                    initFmt = kVal;
                } else if (kName == "ElementName") {
                    initElemName = kVal;
                    initSrcKind = "ElementName";
                } else if (kName == "Source") {
                    initSrcKind = "ExplicitSource";
                } else if (kName == "RelativeSource") {
                    string relBody = kVal;
                    if (relBody.StartsWith("{RelativeSource") && relBody.EndsWith("}")) {
                        relBody = relBody.Substring(15, relBody.Length - 16).Trim();
                        if (relBody.StartsWith("Mode=")) { relBody = relBody.Substring(5).Trim(); }
                    }
                    if (relBody.Length > 0) { initRelSrc = relBody; }
                    initSrcKind = "RelativeSource";
                } else if (kName == "Converter") {
                    string convBody = kVal;
                    if (convBody.StartsWith("{StaticResource ") && convBody.EndsWith("}")) {
                        convBody = convBody.Substring(16, convBody.Length - 17).Trim();
                    } else if (convBody.StartsWith("{DynamicResource ") && convBody.EndsWith("}")) {
                        convBody = convBody.Substring(17, convBody.Length - 18).Trim();
                    }
                    initConv = convBody;
                } else if (kName == "ConverterParameter") {
                    initConvParam = kVal;
                }
            }
        }

        this._xamlBindRelSource = initRelSrc;
        if (this._xamlBindPathBox != null) { this._xamlBindPathBox.Text = initPath; }
        if (this._xamlBindFallbackBox != null) { this._xamlBindFallbackBox.Text = initFb; }
        if (this._xamlBindFormatBox != null) { this._xamlBindFormatBox.Text = initFmt; }
        if (this._xamlBindElemNameBox != null) { this._xamlBindElemNameBox.Text = initElemName; }
        if (this._xamlBindConverterBox != null) { this._xamlBindConverterBox.Text = initConv; }
        if (this._xamlBindConvParamBox != null) { this._xamlBindConvParamBox.Text = initConvParam; }
        if (this._xamlBindFilterBox != null) { this._xamlBindFilterBox.Text = ""; }
        this.SelectXamlBindSourceTab(initSrcKind);
        this.SelectXamlBindMode(initMode);
        this._xamlBindInitialFields = this.CaptureXamlBindingFields(initPath.Trim(), initFb.Trim(), initFmt.Trim(),
            initElemName.Trim(), initSrcKind == "RelativeSource" ? initRelSrc : "", initConv.Trim(), initConvParam.Trim());
        bool propertyElement = resolvedKind == "xaml" && this.XamlPropertyHasObjectSyntax(this._xamlBindTargetProp);
        bool complex = resolvedKind == "xaml" && !simpleBinding &&
            (trimmedBinding.StartsWith("{MultiBinding") || trimmedBinding.StartsWith("{PriorityBinding") ||
             trimmedBinding.StartsWith("{x:Bind") || trimmedBinding.StartsWith("{Binding"));
        this._xamlBindApplyButton.IsEnabled = !(propertyElement || complex);
        this._xamlBindGuardText.Text = propertyElement || complex ? "Edit this binding in XAML code to preserve its object syntax."
            : (initSrcKind == "ExplicitSource" ? "The explicit Source is preserved unless you choose a different source." : "");
        this.RebuildXamlBindingCandidatesList();
        if (resolvedKind == "xaml" && this._xamlDesignDataScope != null && this._xamlDesignDataScope.Length > 0 &&
            (this._xamlDataPanelScope != this._xamlDesignDataScope || this._xamlDataPanelNames == null || this._xamlDataPanelNames.Length == 0)) {
            this._xamlDataPanelEmbeddedOnly = true;
            this.DispatchCommand("xaml_data_panel",
                this.EncodePayloadPair("extra.operation", "open") +
                this.EncodePayloadPair("extra.sampleScope", this._xamlDesignDataScope));
        }

        this.XamlBindingBuilderPopup.PlacementTarget = anchor != null ? anchor : this._xamlCtxPanel;
        this.XamlBindingBuilderPopup.IsOpen = true;
        if (this._xamlBindPathBox != null) {
            this._xamlBindPathBox.Focus();
        }
    }

    public bool IsBrushOrColorXamlProp(string attrName) {
        if (attrName == null || attrName.Length == 0) { return false; }
        string a = attrName.Trim();
        if (a == "Background" || a == "Foreground" || a == "BorderBrush" ||
            a == "Fill" || a == "Stroke" || a == "CaretBrush" ||
            a == "SelectionBrush" || a == "OpacityMask" || a == "Color" ||
            a == "OverlayBrush" || a == "AccentBrush" ||
            a == "HoverBackground" || a == "PressedBackground" || a == "FocusBorderBrush") {
            return true;
        }
        if (a.EndsWith("Brush") || a.EndsWith("Color") || a.EndsWith(".Color")) {
            return true;
        }
        if (this._xamlSchemaPropNames != null && this._xamlSchemaPropKinds != null) {
            for (int i = 0; i < this._xamlSchemaPropNames.Length && i < this._xamlSchemaPropKinds.Length; i += 1) {
                if (this._xamlSchemaPropNames[i] == a) {
                    string pk = this._xamlSchemaPropKinds[i];
                    if (pk != null && (pk.Contains("Brush") || pk.Contains("Color") || pk == "brush" || pk == "color")) {
                        return true;
                    }
                    break;
                }
            }
        }
        return false;
    }

    public bool IsInXamlTemplateScope() {
        if (this._xamlIsolationActive) { return true; }
        if (this._xamlTemplateTargetType != null && this._xamlTemplateTargetType.Length > 0) { return true; }
        if (this._xamlLastInspectedTag == "ControlTemplate" || this._xamlLastInspectedTag == "Style") { return true; }
        return false;
    }

    public bool IsAnimatableXamlProp(string attrName) {
        if (attrName == null || attrName.Length == 0) { return false; }
        string a = attrName.Trim();
        if (a == "x:Name" || a == "Name" || a == "x:Key" || a == "Style" ||
            a == "Command" || a == "Source" || a == "Text" || a == "Content") {
            return false;
        }
        if (this.IsBrushOrColorXamlProp(a)) { return true; }
        if (a == "Opacity" || a == "Width" || a == "Height" ||
            a == "MinWidth" || a == "MaxWidth" || a == "MinHeight" || a == "MaxHeight" ||
            a == "FontSize" || a == "Margin" || a == "Padding" ||
            a == "Canvas.Left" || a == "Canvas.Top" || a == "Panel.ZIndex" ||
            a == "Spacing" || a == "Value" || a == "Minimum" || a == "Maximum" ||
            a == "CornerRadius" || a == "BorderThickness" || a == "StrokeThickness" ||
            a == "RenderTransform" || a == "ScaleX" || a == "ScaleY" ||
            a == "TranslateX" || a == "TranslateY" || a == "Rotation" || a == "RotateAngle" || a == "Angle" ||
            a == "Visibility") {
            return true;
        }
        if (a.StartsWith("RenderTransform.")) { return true; }
        if (this._xamlSchemaPropNames != null && this._xamlSchemaPropKinds != null) {
            for (int i = 0; i < this._xamlSchemaPropNames.Length && i < this._xamlSchemaPropKinds.Length; i += 1) {
                if (this._xamlSchemaPropNames[i] == a) {
                    string pk = this._xamlSchemaPropKinds[i];
                    if (pk == "Float" || pk == "Double" || pk == "Length" || pk == "Number" ||
                        pk == "Int" || pk == "Integer" || pk == "int" || pk == "Color" || pk == "Brush") {
                        return true;
                    }
                    break;
                }
            }
        }
        return false;
    }

    public void OpenXamlPropertyPegMenu(UIElement anchor, int elemId, string attrName, string curVal) {
        int srcKind = this.FindStagedXamlPropSource(attrName == null ? "" : attrName);
        this.OpenXamlPropertyPegMenuEx(anchor, elemId, attrName, srcKind, curVal);
    }

    public void OpenXamlPropertyPegMenuEx(UIElement anchor, int elemId, string attrName, int sourceKind, string curVal) {
        string nextAttr = attrName == null ? "" : attrName;
        if (this._xamlPropPegMenu != null && this._xamlPropPegMenu.IsOpen &&
            (this.IsSameElement(this._xamlPropPegMenu.PlacementTarget, anchor) ||
             (this._xamlPegElemId == elemId && this._xamlPegAttr == nextAttr))) {
            this._xamlPropPegMenu.IsOpen = false;
            return;
        }
        if (this.XamlBindingBuilderPopup != null && this.XamlBindingBuilderPopup.IsOpen) {
            this.XamlBindingBuilderPopup.IsOpen = false;
        }
        if (this._xamlPropPegMenu != null) {
            this._xamlPropPegMenu.IsOpen = false;
            this._xamlPropPegMenu.DisposeSubtree();
            this._xamlPropPegMenu = null;
        }

        this._xamlPegAnchor = anchor;
        this._xamlPegElemId = elemId;
        this._xamlPegAttr = nextAttr;
        this._xamlPegVal = curVal == null ? "" : curVal;

        var self = this;
        int capId = elemId;
        string capAttr = nextAttr;
        string capVal = this._xamlPegVal;
        int effSrc = sourceKind;
        string selName = this.GetSelectedXamlElementName();
        string evalVal = "";
        string evalSbName = "";
        int evalState = this.TryEvalActiveStoryboardProperty(selName, capAttr, ref evalVal, ref evalSbName);
        if (effSrc == 0 && evalState > 0) {
            effSrc = 5;
        }

        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);

        // 1. Reset to Default (omitted when property is already Default/Inherited with no local value)
        if (sourceKind != 0 && (sourceKind != 5 || capVal.Length > 0)) {
            var miReset = new MenuItem("Reset to Default");
            miReset.Click += (object s, RoutedEventArgs e) => {
                self.RemoveXamlAttrEdit(capId, capAttr);
            };
            cm.AddItem(miReset);
        }

        // 2. Data Binding
        if (capAttr != "x:Name" && capAttr != "Name") {
            var miBind = new MenuItem("Create Data Binding...");
            miBind.Click += (object s, RoutedEventArgs e) => {
                self.OpenXamlBindingBuilderPopup(self._xamlPegAnchor, capId, capAttr, capVal);
            };
            cm.AddItem(miBind);
        }

        // 3. Scope-gated TemplateBinding (ONLY inside ControlTemplate / Style template scope)
        if (this.IsInXamlTemplateScope() && capAttr != "x:Name" && capAttr != "Name") {
            this._xamlPegMiTplBind = new MenuItem("TemplateBinding {" + capAttr + "}");
            this._xamlPegMiTplBind.Click += (object s, RoutedEventArgs e) => {
                self.CommitXamlAttrEdit(capId, capAttr, "{TemplateBinding " + capAttr + "}");
            };
            cm.AddItem(this._xamlPegMiTplBind);
        } else {
            this._xamlPegMiTplBind = null;
        }

        // 4. Contextual Animation Keyframe action (for animatable properties when recording or Storyboard active)
        bool hasStoryboard = this._xamlVsmRecording || (this._sbTrackTargets != null && this._sbTrackTargets.Length > 0);
        if (hasStoryboard && this.IsAnimatableXamlProp(capAttr)) {
            string tStr = this.FormatFixed2(this._xamlSbPlayheadSec) + "s";
            if (evalState == 2) {
                var miRemKey = new MenuItem("Remove Keyframe @ " + tStr);
                miRemKey.Click += (object s, RoutedEventArgs e) => {
                    self.UpsertOrRemoveStoryboardKeyframeAtPlayhead(capId, capAttr, capVal, false, true);
                };
                cm.AddItem(miRemKey);
            } else {
                var miAddKey = new MenuItem("Add Keyframe @ " + tStr);
                string keyValSeed = evalState == 1 ? evalVal : capVal;
                miAddKey.Click += (object s, RoutedEventArgs e) => {
                    self.UpsertOrRemoveStoryboardKeyframeAtPlayhead(capId, capAttr, keyValSeed, true, false);
                };
                cm.AddItem(miAddKey);
            }
        }

        // 5. Per-property Resource Extraction (element-level Style/Template actions live on Element Header & Objects tree)
        if (sourceKind == 1 && capVal.Length > 0 && !capVal.Trim().StartsWith("{") &&
            !capAttr.Contains(":") && !capAttr.Contains(".") && capAttr != "Name" && capAttr != "Style") {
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
        }

        // 6. Type-aware Brush Resource shortcuts (ONLY on Brush/Color properties!)
        if (this.IsBrushOrColorXamlProp(capAttr)) {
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
        }

        this._xamlPropPegMenu = cm;
        this._xamlPropPegMenu.PlacementTarget = anchor;
        this._xamlPropPegMenu.IsOpen = true;
    }

    public void UpdatePropertyPegVisual(Border pegBtn, string attrName, int baseSourceKind, string curVal, int evalState, string sbName) {
        if (pegBtn == null) { return; }
        Border pegSquare = pegBtn.Child as Border;
        if (pegSquare == null) { return; }
        int effKind = (baseSourceKind == 5 || evalState > 0) ? 5 : baseSourceKind;
        string capVal = curVal == null ? "" : curVal;
        string tip = attrName + " — Default / Inherited (Click for Property Marker menu)";
        if (effKind == 0) {
            pegSquare.BorderThickness = new Thickness(1.2f);
            pegSquare.BorderBrush = new SolidColorBrush("#FF6B7280");
            pegSquare.Background = new SolidColorBrush("#00000000");
        } else if (effKind == 1) {
            pegSquare.BorderThickness = new Thickness(1.0f);
            pegSquare.BorderBrush = new SolidColorBrush("#FFFFFFFF");
            pegSquare.Background = new SolidColorBrush("#FFFFFFFF");
            tip = attrName + " — Local Value (" + capVal + ")";
        } else if (effKind == 2) {
            pegSquare.BorderThickness = new Thickness(1.0f);
            pegSquare.BorderBrush = new SolidColorBrush("#FF22C55E");
            pegSquare.Background = new SolidColorBrush("#FF22C55E");
            tip = attrName + " — Resource Reference (" + capVal + ")";
        } else if (effKind == 3) {
            pegSquare.BorderThickness = new Thickness(1.0f);
            pegSquare.BorderBrush = new SolidColorBrush("#FFF59E0B");
            pegSquare.Background = new SolidColorBrush("#FFF59E0B");
            tip = attrName + " — Data Binding (" + capVal + ")";
        } else if (effKind == 4) {
            pegSquare.BorderThickness = new Thickness(1.0f);
            pegSquare.BorderBrush = new SolidColorBrush("#FF06B6D4");
            pegSquare.Background = new SolidColorBrush("#FF06B6D4");
            tip = attrName + " — TemplateBinding (" + capVal + ")";
        } else {
            pegSquare.BorderThickness = new Thickness(1.0f);
            pegSquare.BorderBrush = new SolidColorBrush("#FFA855F7");
            pegSquare.Background = new SolidColorBrush("#FFA855F7");
            string sbDisp = (sbName != null && sbName.Length > 0) ? sbName : "Storyboard / VSM";
            tip = attrName + " — Animated by " + sbDisp;
        }
        pegBtn.SetToolTip(tip);
    }

    public Border BuildPropertyPegButton(int elemId, string attrName, int sourceKind, string curVal) {
        var self = this;
        int capId = elemId;
        string capAttr = attrName;
        string capVal = curVal == null ? "" : curVal;
        int capSrc = sourceKind;

        var pegBtn = new Border();
        pegBtn.Width = 14.0f;
        pegBtn.Height = 14.0f;
        pegBtn.Padding = new Thickness(0.0f);
        pegBtn.CornerRadius = new CornerRadius(2.0f);
        pegBtn.BorderThickness = new Thickness(0.0f);
        pegBtn.HorizontalAlignment = HorizontalAlignment.Center;
        pegBtn.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(pegBtn, "Theme.Transparent");

        var pegSquare = new Border();
        pegSquare.Width = 8.0f;
        pegSquare.Height = 8.0f;
        pegSquare.CornerRadius = new CornerRadius(1.5f);
        pegSquare.HorizontalAlignment = HorizontalAlignment.Center;
        pegSquare.VerticalAlignment = VerticalAlignment.Center;
        pegSquare.IsHitTestVisible = false;
        pegBtn.Child = pegSquare;

        string evalVal = "";
        string evalSb = "";
        int evalState = this.TryEvalActiveStoryboardProperty(this.GetSelectedXamlElementName(), capAttr, ref evalVal, ref evalSb);
        this.UpdatePropertyPegVisual(pegBtn, capAttr, capSrc, capVal, evalState, evalSb);

        pegBtn.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            int latestSrc = self.FindStagedXamlPropSource(capAttr);
            if (latestSrc == 0) { latestSrc = capSrc; }
            self.OpenXamlPropertyPegMenuEx(pegBtn, capId, capAttr, latestSrc, capVal);
            if (e != null) { e.Handled = true; }
        };
        pegBtn.MouseRightButtonUp += (object s, MouseButtonEventArgs e) => {
            int latestSrc = self.FindStagedXamlPropSource(capAttr);
            if (latestSrc == 0) { latestSrc = capSrc; }
            self.OpenXamlPropertyPegMenuEx(pegBtn, capId, capAttr, latestSrc, capVal);
            if (e != null) { e.Handled = true; }
        };
        return pegBtn;
    }

    public Border BuildKeyframeDiamondButton(int elemId, string attrName, string fallbackVal) {
        var self = this;
        int capId = elemId;
        string capAttr = attrName;
        string capFallback = fallbackVal == null ? "" : fallbackVal;

        var diamBtn = new Border();
        diamBtn.Width = 14.0f;
        diamBtn.Height = 14.0f;
        diamBtn.Padding = new Thickness(0.0f);
        diamBtn.CornerRadius = new CornerRadius(2.0f);
        diamBtn.BorderThickness = new Thickness(0.0f);
        diamBtn.HorizontalAlignment = HorizontalAlignment.Center;
        diamBtn.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(diamBtn, "Theme.Transparent");
        diamBtn.Child = this.MakeVectorIcon("diamond_hollow", 9.5f, "Theme.TextMuted");
        diamBtn.Visibility = Visibility.Collapsed;

        diamBtn.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self.UpsertOrRemoveStoryboardKeyframeAtPlayhead(capId, capAttr, capFallback, false, false);
            if (e != null) { e.Handled = true; }
        };
        return diamBtn;
    }

    public Border WrapAnimatedInputFrame(UIElement input) {
        var frame = new Border();
        frame.CornerRadius = new CornerRadius(3.0f);
        frame.BorderThickness = new Thickness(1.0f);
        frame.Padding = new Thickness(0.0f);
        this.BindThemeBackground(frame, "Theme.Transparent");
        this.BindThemeBorder(frame, "Theme.Transparent");
        frame.Child = input;
        return frame;
    }

    public void RegisterAnimInspectorBinding(
        string propName, int elemId, int controlKind,
        UIElement inputCtrl, Border animFrame, Border diamBtn, Border pegBtn, TextBlock dropText,
        string baseVal, float defNum, bool isAuto, bool allowAutoWord, int decimals, int baseSrcKind) {
        if (this._animBindProps == null) {
            this.ClearAnimInspectorBindings();
        }
        this._animBindProps.Push(propName == null ? "" : propName);
        this._animBindElemIds.Push(elemId);
        this._animBindKinds.Push(controlKind);
        this._animBindInputs.Push(inputCtrl);
        this._animBindFrames.Push(animFrame);
        this._animBindDiamonds.Push(diamBtn);
        this._animBindPegBtns.Push(pegBtn);
        this._animBindDropTexts.Push(dropText);
        this._animBindBaseVals.Push(baseVal == null ? "" : baseVal);
        this._animBindDefaults.Push(defNum);
        this._animBindIsAuto.Push(isAuto);
        this._animBindAllowAutoWord.Push(allowAutoWord);
        this._animBindDecimals.Push(decimals);
        this._animBindBaseSrcKinds.Push(baseSrcKind);
        this._animBindLastVisualMode.Push(-1);
    }

    public void ApplyAnimStateToBinding(int bi, string selName, bool liveActive, string tStr) {
        if (this._animBindProps == null || bi < 0 || bi >= this._animBindProps.Length) { return; }
        string propName = this._animBindProps[bi];
        int kind = this._animBindKinds[bi];
        UIElement ctrl = this._animBindInputs[bi];
        Border frame = this._animBindFrames[bi];
        Border diam = this._animBindDiamonds[bi];
        Border peg = this._animBindPegBtns[bi];
        TextBlock dropTxt = this._animBindDropTexts[bi];
        string baseVal = this._animBindBaseVals[bi];
        float defNum = this._animBindDefaults[bi];
        bool isAuto = this._animBindIsAuto[bi];
        bool allowAutoWord = this._animBindAllowAutoWord[bi];
        int baseSrc = this._animBindBaseSrcKinds[bi];

        string evalVal = "";
        string sbName = "";
        int evalState = this.TryEvalActiveStoryboardProperty(selName, propName, ref evalVal, ref sbName);

        int nextMode = 0; // 0=State A (Base), 1=State B (Interpolated), 2=State C (Exact Keyframe), 3=RecReady (no track yet)
        if (this._xamlWorkspaceMode == "Animate" && liveActive && evalState == 2) { nextMode = 2; }
        else if (this._xamlWorkspaceMode == "Animate" && liveActive && evalState == 1) { nextMode = 1; }
        else if ((this._xamlVsmRecording || this._xamlWorkspaceMode == "Animate") && this.IsAnimatableXamlProp(propName)) { nextMode = 3; }

        int visKey = nextMode * 4 + evalState;
        int prevKey = (this._animBindLastVisualMode != null && bi < this._animBindLastVisualMode.Length)
            ? this._animBindLastVisualMode[bi]
            : -1;

        if (prevKey != visKey) {
            if (this._animBindLastVisualMode != null && bi < this._animBindLastVisualMode.Length) {
                this._animBindLastVisualMode[bi] = visKey;
            }
            if (peg != null) {
                this.UpdatePropertyPegVisual(peg, propName, baseSrc, baseVal, evalState, sbName);
            }
            if (nextMode == 2) {
                // State C: Exact Keyframe Hit at playhead t (<= 0.015s)
                if (frame != null) {
                    this.BindThemeBackground(frame, "Theme.AnimKeyBg");
                    this.BindThemeBorder(frame, "Theme.AnimKeyBorder");
                }
                if (diam != null) {
                    diam.Visibility = Visibility.Visible;
                    diam.Child = this.MakeVectorIcon("diamond_solid", 9.5f, "Theme.Danger");
                }
            } else if (nextMode == 1) {
                // State B: Interpolated Between Keyframes
                if (frame != null) {
                    this.BindThemeBackground(frame, "Theme.AnimInterpBg");
                    this.BindThemeBorder(frame, "Theme.AnimInterpBorder");
                }
                if (diam != null) {
                    diam.Visibility = Visibility.Visible;
                    diam.Child = this.MakeVectorIcon("diamond_hollow", 9.5f, "Theme.Warning");
                }
            } else if (nextMode == 3) {
                // Recording ON, no track yet -> clean frame + subtle hollow diamond to keyframe in 1 click
                if (frame != null) {
                    this.BindThemeBackground(frame, "Theme.Transparent");
                    this.BindThemeBorder(frame, "Theme.Transparent");
                }
                if (diam != null) {
                    diam.Visibility = Visibility.Visible;
                    diam.Child = this.MakeVectorIcon("diamond_hollow", 9.5f, "Theme.TextMuted");
                }
            } else {
                // State A: Base / Not recording & no active scrub override
                if (frame != null) {
                    this.BindThemeBackground(frame, "Theme.Transparent");
                    this.BindThemeBorder(frame, "Theme.Transparent");
                }
                if (diam != null) {
                    diam.Visibility = Visibility.Collapsed;
                }
            }
        }

        if (diam != null && nextMode != 0) {
            if (this._xamlAnimationTarget == "VisualState") {
                diam.SetToolTip(propName + " — Record value in state " + this._xamlActiveVsmState);
            } else if (nextMode == 2) {
                diam.SetToolTip(propName + " — Keyframe (" + evalVal + ") @ " + tStr + " (Click to remove Keyframe)");
            } else if (nextMode == 1) {
                diam.SetToolTip(propName + " — Interpolated (" + evalVal + ") @ " + tStr + " (Click to insert Keyframe)");
            } else {
                diam.SetToolTip(propName + " — Click to insert Keyframe @ " + tStr);
            }
        }

        // Lightweight value-only sync into input controls (guarded so no re-entrant edit fires)
        bool showLiveVal = liveActive && evalState > 0 && evalVal != null && evalVal.Length > 0;
        this._suppressAnimInspectorSync = true;
        if (kind == 1 && (ctrl is NumericScrubber)) {
            NumericScrubber sc = ctrl as NumericScrubber;
            if (showLiveVal) {
                sc.IsAutoPlaceholder = false;
                sc.Value = ParseUtil.ParseFloat(evalVal, defNum);
            } else {
                sc.Value = isAuto ? (defNum > 0.0f ? defNum : 0.0f) : ParseUtil.ParseFloat(baseVal, defNum);
                sc.IsAutoPlaceholder = allowAutoWord && isAuto;
            }
        } else if (kind == 0 && (ctrl is TextBox)) {
            TextBox tb = ctrl as TextBox;
            string nextTxt = showLiveVal ? evalVal : baseVal;
            if (tb.Text != nextTxt) {
                tb.Text = nextTxt;
            }
        } else if (kind == 2 && dropTxt != null) {
            dropTxt.Text = showLiveVal ? evalVal : (baseVal.Length > 0 ? baseVal : "Default");
        } else if (kind == 3 && (ctrl is ColorPicker)) {
            ColorPicker cp = ctrl as ColorPicker;
            string hexToUse = showLiveVal ? evalVal : baseVal;
            if (hexToUse != null && hexToUse.StartsWith("#")) {
                this.ApplyHexToColorPicker(cp, hexToUse, "#FF007ACC");
            }
        }
        this._suppressAnimInspectorSync = false;
    }

    public void SyncXamlInspectorPlayheadValues() {
        if (this._animBindProps == null || this._animBindProps.Length == 0) { return; }
        string selName = this.GetSelectedXamlElementName();
        bool liveActive = this.IsStoryboardLiveEvalActive();
        string tStr = this.FormatFixed2(this._xamlSbPlayheadSec) + "s";
        for (int bi = 0; bi < this._animBindProps.Length; bi += 1) {
            this.ApplyAnimStateToBinding(bi, selName, liveActive, tStr);
        }
    }

    // ========================================================================
    // Row Builders: TextBox, NumericScrubber, Dual Scrubber, Enum, Thickness
    // ========================================================================
    public TextBox MakeCompactXamlTextBox(string initText, string placeholder, float fontSize) {
        var box = new TextBox();
        this.StyleStudioTextBox(box);
        box.Text = initText == null ? "" : initText;
        if (placeholder != null && placeholder.Length > 0) {
            box.PlaceholderText = placeholder;
        }
        box.Height = 24.0f;
        box.FontSize = fontSize < 11.5f ? 12.0f : fontSize;
        box.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        box.Padding = new Thickness(6.0f, 1.0f, 6.0f, 1.0f);
        box.MarkLocalProperty("Padding");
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

    public StackPanel MakeAnimPegStrip(Border diamBtn, Border pegBtn) {
        var strip = new StackPanel();
        strip.Orientation = Orientation.Horizontal;
        strip.Spacing = 2.0f;
        strip.VerticalAlignment = VerticalAlignment.Center;
        if (diamBtn != null) { strip.AddChild(diamBtn); }
        if (pegBtn != null) { strip.AddChild(pegBtn); }
        return strip;
    }

    public string FormatXamlPropDisplayLabel(string attrName) {
        if (attrName == null || attrName.Length == 0) { return ""; }
        if (attrName == "HorizontalAlignment") { return "H-Align"; }
        if (attrName == "VerticalAlignment") { return "V-Align"; }
        if (attrName == "HorizontalContentAlignment") { return "Content H"; }
        if (attrName == "VerticalContentAlignment") { return "Content V"; }
        if (attrName == "HorizontalScrollBarVisibility") { return "H-Scroll"; }
        if (attrName == "VerticalScrollBarVisibility") { return "V-Scroll"; }
        if (attrName == "IsHitTestVisible") { return "Hit Test"; }
        if (attrName == "IsIndeterminate") { return "Indeterminate"; }
        if (attrName == "IsSnapToTickEnabled") { return "Snap Ticks"; }
        if (attrName == "PlaceholderText") { return "Placeholder"; }
        if (attrName == "CommandParameter") { return "Cmd Param"; }
        if (attrName == "CharacterSpacing") { return "Letter Sp"; }
        if (attrName == "StrokeThickness") { return "Stroke W"; }
        if (attrName == "StrokeDashArray") { return "Dash Array"; }
        if (attrName == "StrokeStartLineCap") { return "Start Cap"; }
        if (attrName == "StrokeEndLineCap") { return "End Cap"; }
        if (attrName == "DisplayMemberPath") { return "DisplayPath"; }
        if (attrName == "SelectedValuePath") { return "ValuePath"; }
        if (attrName == "SelectedIndex") { return "Sel Index"; }
        if (attrName == "SelectedItem") { return "Sel Item"; }
        if (attrName == "TabStripPlacement") { return "Tab Strip"; }
        if (attrName == "StretchDirection") { return "Stretch Dir"; }
        if (attrName == "CanContentScroll") { return "Item Scroll"; }
        if (attrName == "LastChildFill") { return "Last Fill"; }
        if (attrName == "ShowGridLines") { return "Grid Lines"; }
        if (attrName == "RowSpacing") { return "Row Gap"; }
        if (attrName == "ColumnSpacing") { return "Col Gap"; }
        if (attrName == "FirstColumn") { return "First Col"; }
        if (attrName == "ClipToBounds") { return "Clip Bounds"; }
        if (attrName == "BlendMode") { return "Blend Mode"; }
        if (attrName == "FlowDirection") { return "Flow Dir"; }
        if (attrName == "TickFrequency") { return "Tick Step"; }
        if (attrName == "AcceptsReturn") { return "Multiline"; }
        if (attrName == "PasswordChar") { return "Mask Char"; }
        if (attrName == "DockPanel.Dock") { return "Dock"; }
        if (attrName == "Panel.ZIndex") { return "Z-Index"; }
        if (attrName == "RenderTransformOrigin") { return "Pivot XY"; }
        return attrName;
    }

    public string GetXamlPropInputPlaceholder(string attrName) {
        if (attrName == null || attrName.Length == 0) { return "Default"; }
        if (attrName == "x:Name" || attrName == "Name") { return "ElementName"; }
        if (attrName == "Margin" || attrName == "Padding" || attrName == "BorderThickness" || attrName == "NineSlice") { return "0 or L,T,R,B"; }
        if (attrName == "CornerRadius") { return "0 or TL,TR,BR,BL"; }
        if (attrName == "RenderTransformOrigin" || attrName == "StartPoint" || attrName == "EndPoint" ||
            attrName == "Center" || attrName == "GradientOrigin") { return "0.5,0.5"; }
        if (attrName == "RenderTransform") { return "rotate(0)"; }
        if (attrName == "Style") { return "{StaticResource Key}"; }
        if (attrName == "Command") { return "{Binding Command}"; }
        if (attrName == "CommandParameter") { return "Param / {Binding ...}"; }
        if (attrName == "ItemsSource") { return "{Binding Items}"; }
        if (attrName == "SelectedItem") { return "{Binding CurrentItem, Mode=TwoWay}"; }
        if (attrName == "DisplayMemberPath" || attrName == "SelectedValuePath") { return "PropertyName"; }
        if (attrName == "Source" || attrName == "ImageSource") { return "Assets/image.png"; }
        if (attrName == "Data") { return "M 0,0 L 10,10 Z"; }
        if (attrName == "Points") { return "0,0 24,0 12,20"; }
        if (attrName == "StrokeDashArray") { return "4,2"; }
        if (attrName == "FontFamily") { return "Segoe UI, Inter"; }
        if (attrName == "Text" || attrName == "Content" || attrName == "Header" || attrName == "Title") { return "Text / {Binding ...}"; }
        if (attrName == "ToolTip" || attrName == "PlaceholderText") { return "Hint / {aero:Loc ...}"; }
        if (attrName == "PasswordChar") { return "●"; }
        if (attrName == "GroupName") { return "RadioGroup"; }
        if (this.IsBrushOrColorXamlProp(attrName)) { return "#FFRRGGBB / Resource"; }
        return "Default";
    }

    public string GetXamlPropInputTooltip(string attrName) {
        if (attrName == null || attrName.Length == 0) { return ""; }
        if (attrName == "Margin" || attrName == "Padding" || attrName == "BorderThickness" || attrName == "NineSlice") {
            return attrName + " — Uniform (e.g. \"4\"), H,V (e.g. \"8,4\"), or Left,Top,Right,Bottom (e.g. \"4,2,4,2\")";
        }
        if (attrName == "CornerRadius") {
            return "CornerRadius — Uniform (e.g. \"6\") or TopLeft,TopRight,BottomRight,BottomLeft";
        }
        if (attrName == "RenderTransformOrigin") {
            return "RenderTransformOrigin — Normalized pivot X,Y in 0..1 (e.g. \"0.5,0.5\")";
        }
        if (attrName == "RenderTransform") {
            return "RenderTransform — Inline rotation e.g. \"rotate(15)\" or use the Artboard rotation handle";
        }
        if (attrName == "Style") {
            return "Style — Resource reference e.g. \"{StaticResource PrimaryButtonStyle}\"";
        }
        if (attrName == "Command") {
            return "Command — ViewModel ICommand binding e.g. \"{Binding SaveCommand}\"";
        }
        if (attrName == "ItemsSource") {
            return "ItemsSource — Collection binding e.g. \"{Binding InventoryItems}\"";
        }
        if (attrName == "Data") {
            return "Data — SVG path geometry string e.g. \"M 0,0 L 24,0 L 12,20 Z\"";
        }
        if (attrName == "StrokeDashArray") {
            return "StrokeDashArray — Dash/gap lengths in stroke thickness multiples (e.g. \"4,2\")";
        }
        if (this.IsBrushOrColorXamlProp(attrName)) {
            return attrName + " — #AARRGGBB hex, named color (e.g. Transparent), or {DynamicResource Theme.Accent}";
        }
        return attrName;
    }

    public bool IsBindableXamlProp(string attrName) {
        if (this.IsExposedXamlComponentString(attrName)) { return true; }
        return attrName == "Text" || attrName == "Content" || attrName == "Header" || attrName == "Title" ||
               attrName == "Value" || attrName == "Minimum" || attrName == "Maximum" ||
               attrName == "ItemsSource" || attrName == "SelectedItem" || attrName == "SelectedIndex" ||
               attrName == "IsChecked" || attrName == "IsExpanded" || attrName == "IsIndeterminate" ||
               attrName == "Source" || attrName == "StateMachine" || attrName == "Artboard" ||
               attrName == "Command" || attrName == "CommandParameter" ||
               attrName == "PlaceholderText" || attrName == "ToolTip" || attrName == "Tag" ||
               attrName == "IsEnabled" || attrName == "Visibility" || attrName == "Opacity" ||
               attrName == "Background" || attrName == "Foreground" || attrName == "BorderBrush" ||
               attrName == "Fill" || attrName == "Stroke" || attrName == "Data" ||
               attrName == "TrimStart" || attrName == "TrimEnd" ||
               attrName == "Speed" || attrName == "IsPaused";
    }

    public Button MakeBindingPillButton(int elemId, string attrName, string curVal) {
        var self = this;
        int capId = elemId;
        string capAttr = attrName;
        string capVal = curVal == null ? "" : curVal;
        bool isBound = capVal.StartsWith("{Binding") || capVal.StartsWith("{Bind");
        string label = isBound ? "{Bind}" : "Bind";
        var pill = new Button();
        pill.Height = 22.0f;
        pill.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        pill.CornerRadius = new CornerRadius(8.0f);
        pill.BorderThickness = new Thickness(1.0f);
        pill.FontSize = 11.5f;
        pill.FontWeight = "Bold";
        pill.SetContent(label);
        this.BindThemeBackground(pill, isBound ? "Theme.Accent" : "Theme.AccentSubtle");
        this.BindThemeBorder(pill, isBound ? "Theme.BorderFocus" : "Theme.AccentHover");
        this.BindThemeForeground(pill, isBound ? "Theme.TextOnAccent" : "Theme.AccentHover");
        this.MarkButtonLocalChrome(pill);
        pill.SetToolTip("Data Binding Pill — Bind " + attrName + " to a RealScript ViewModel member");
        pill.Click += (object s, RoutedEventArgs e) => {
            self.OpenXamlBindingBuilderPopup(pill, capId, capAttr, capVal);
        };
        return pill;
    }

    public Grid MakeBlendPropRow(int elemId, string attrName, string curVal, int sourceKind) {
        var self = this;
        int capId = elemId;
        string capAttr = attrName;
        bool mixed = this.IsXamlPropMixed(attrName);
        string origVal = mixed ? "" : (curVal == null ? "" : curVal);
        bool animatable = this.IsAnimatableXamlProp(attrName);
        var committedRef = new string[0];
        committedRef.Push(origVal);

        var row = new Grid();
        row.SetColumnDefinitions("88,*,Auto");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock(this.FormatXamlPropDisplayLabel(attrName));
        lbl.FontSize = 12.0f;
        lbl.FontWeight = sourceKind != 0 ? "Bold" : "Normal";
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        this.BindThemeForeground(lbl, sourceKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);

        string phText = mixed ? "— (Mixed)" : this.GetXamlPropInputPlaceholder(attrName);
        TextBox box = this.MakeCompactXamlTextBox(origVal, phText, 12.0f);
        string tipText = this.GetXamlPropInputTooltip(attrName);
        if (tipText.Length > 0) {
            box.SetToolTip(tipText);
            lbl.SetToolTip(tipText);
        }
        Border animFrame = this.WrapAnimatedInputFrame(box);
        UIElement.SetGridColumn(animFrame, 1);
        box.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                string nv = box.Text == null ? "" : box.Text.Trim();
                if (nv.Length == 0 && committedRef[0].Length > 0 && !self._xamlVsmRecording) {
                    committedRef[0] = "";
                    self.RemoveXamlAttrEdit(capId, capAttr);
                } else if (nv != committedRef[0] && (nv.Length > 0 || !mixed)) {
                    committedRef[0] = nv;
                    self.CommitXamlAttrEdit(capId, capAttr, nv);
                }
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Escape) {
                box.Text = committedRef[0];
                if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.Focus(); }
                ke.Handled = true;
            }
        };
        box.LostFocus += (object s, RoutedEventArgs re) => {
            if (self._suppressAnimInspectorSync) { return; }
            string rawV = box.Text == null ? "" : box.Text;
            string trimV = rawV.Trim();
            string expectedVal = committedRef[0];
            if (self.IsStoryboardLiveEvalActive()) {
                string evV = "";
                string evSb = "";
                int evSt = self.TryEvalActiveStoryboardProperty(self.GetSelectedXamlElementName(), capAttr, ref evV, ref evSb);
                if (evSt > 0 && evV.Length > 0) { expectedVal = evV; }
            }
            if (trimV != expectedVal.Trim()) {
                if (trimV.Length == 0 && committedRef[0].Length > 0 && !self._xamlVsmRecording) {
                    committedRef[0] = "";
                    self.RemoveXamlAttrEdit(capId, capAttr);
                } else if (trimV.Length > 0) {
                    committedRef[0] = rawV;
                    self.CommitXamlAttrEdit(capId, capAttr, rawV);
                }
            }
        };

        Border diam = animatable ? this.BuildKeyframeDiamondButton(elemId, attrName, origVal) : null;
        Border peg = this.BuildPropertyPegButton(elemId, attrName, sourceKind, origVal);
        var markerStrip = new StackPanel();
        markerStrip.Orientation = Orientation.Horizontal;
        markerStrip.Spacing = 2.0f;
        markerStrip.VerticalAlignment = VerticalAlignment.Center;
        if (this.IsBindableXamlProp(attrName)) {
            markerStrip.AddChild(this.MakeBindingPillButton(elemId, attrName, origVal));
        }
        if (diam != null) { markerStrip.AddChild(diam); }
        if (peg != null) { markerStrip.AddChild(peg); }
        UIElement.SetGridColumn(markerStrip, 2);

        if (animatable) {
            this.RegisterAnimInspectorBinding(
                attrName, elemId, 0, box, animFrame, diam, peg, null,
                origVal, 0.0f, origVal.Length == 0, false, 2, sourceKind);
        }

        row.AddChild(lbl);
        row.AddChild(animFrame);
        row.AddChild(markerStrip);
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
        bool isAutoDimension = allowAutoReset &&
            (propName == "Width" || propName == "Height" ||
             propName == "MinWidth" || propName == "MaxWidth" ||
             propName == "MinHeight" || propName == "MaxHeight" ||
             propName == "ItemWidth" || propName == "ItemHeight" ||
             propName == "LineHeight" || propName == "Canvas.Left" ||
             propName == "Canvas.Top" || propName == "Canvas.Right" ||
             propName == "Canvas.Bottom");
        bool animatable = this.IsAnimatableXamlProp(propName);

        var row = new Grid();
        row.SetColumnDefinitions(isAutoDimension ? "88,*,30,Auto" : "88,*,Auto");
        row.ColumnSpacing = 4.0f;

        string dispLabel = (labelTxt == propName) ? this.FormatXamlPropDisplayLabel(propName) : labelTxt;
        var lbl = new TextBlock(dispLabel);
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        lbl.SetToolTip(propName);
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);

        var sc = new NumericScrubber();
        sc.MinWidth = 56.0f;
        sc.Height = 24.0f;
        sc.Label = (badgeGlyph != null && badgeGlyph.Length > 0) ? badgeGlyph : labelTxt.Substring(0, 1);
        sc.Minimum = minV;
        sc.Maximum = maxV;
        sc.Step = stepV;
        sc.Decimals = decimals;
        sc.PropertyPath = propName;
        sc.Value = isAuto ? defaultVal : ParseUtil.ParseFloat(curVal, defaultVal);
        sc.AllowAutoReset = allowAutoReset;
        sc.IsAutoPlaceholder = isAutoDimension && isAuto;
        sc.IsMixed = mixed;
        sc.ValueChanged += (object s, ValueEditLifecycleEventArgs ev) => {
            if (self._suppressAnimInspectorSync) { return; }
            if (ev.Phase == EditLifecyclePhase.Change) {
                self.PreviewLiveAttrOnArtboard(capProp, ev.NewValue, "");
            }
        };
        sc.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
            if (self._suppressAnimInspectorSync) { return; }
            self.CommitXamlAttrEdit(capId, capProp, self.FormatScrubberAttrValue(ev.NewValue, capDec));
        };
        sc.AutoResetRequested += (object s, ValueEditLifecycleEventArgs ev) => {
            if (self._suppressAnimInspectorSync) { return; }
            self.RemoveXamlAttrEdit(capId, capProp);
        };
        Border animFrame = this.WrapAnimatedInputFrame(sc);
        UIElement.SetGridColumn(animFrame, 1);

        row.AddChild(lbl);
        row.AddChild(animFrame);

        if (isAutoDimension) {
            var btnAuto = this.MakeTinyButton("Auto", "Reset " + propName + " to Auto",
                "Theme.Transparent",
                isAuto ? "Theme.AccentHover" : "Theme.TextMuted", "");
            btnAuto.Height = 22.0f;
            btnAuto.FontSize = 10.5f;
            btnAuto.Padding = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);
            btnAuto.BorderThickness = new Thickness(0.0f);
            this.BindThemeBorder(btnAuto, "Theme.Transparent");
            this.MarkButtonLocalChrome(btnAuto);
            btnAuto.Click += (object s, RoutedEventArgs e) => {
                self.RemoveXamlAttrEdit(capId, capProp);
            };
            UIElement.SetGridColumn(btnAuto, 2);
            row.AddChild(btnAuto);
        }

        string fallbackKeyVal = isAuto ? this.FormatScrubberAttrValue(defaultVal, decimals) : curVal;
        Border diam = animatable ? this.BuildKeyframeDiamondButton(elemId, propName, fallbackKeyVal) : null;
        Border peg = this.BuildPropertyPegButton(elemId, propName, srcKind, curVal);
        var markerStrip = new StackPanel();
        markerStrip.Orientation = Orientation.Horizontal;
        markerStrip.Spacing = 2.0f;
        markerStrip.VerticalAlignment = VerticalAlignment.Center;
        if (propName == "Value" || propName == "SelectedIndex" || propName == "TrimEnd") {
            markerStrip.AddChild(this.MakeBindingPillButton(elemId, propName, curVal));
        }
        if (diam != null) { markerStrip.AddChild(diam); }
        if (peg != null) { markerStrip.AddChild(peg); }
        UIElement.SetGridColumn(markerStrip, isAutoDimension ? 3 : 2);
        row.AddChild(markerStrip);

        if (animatable) {
            this.RegisterAnimInspectorBinding(
                propName, elemId, 1, sc, animFrame, diam, peg, null,
                curVal, defaultVal, isAuto, isAutoDimension, decimals, srcKind);
        }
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
            bool animatable = this.IsAnimatableXamlProp(capP);

            var sub = new Grid();
            sub.SetColumnDefinitions(allowAutoBtn ? "*,20,Auto" : "*,Auto");
            sub.ColumnSpacing = 2.0f;
            UIElement.SetGridColumn(sub, ci == 0 ? 0 : 2);

            UIElement boundCtrl = null;
            int boundKind = -1;
            Border animFrame = null;
            bool showAutoWord = isAuto && allowAutoBtn;

            if (curV.StartsWith("{")) {
                TextBox tb = this.MakeCompactXamlTextBox(curV, "Auto", 9.8f);
                animFrame = this.WrapAnimatedInputFrame(tb);
                UIElement.SetGridColumn(animFrame, 0);
                tb.KeyDown += (object s, KeyEventArgs ke) => {
                    if (ke.Key == KeyCode.Enter) {
                        string nv = tb.Text == null ? "" : tb.Text.Trim();
                        if (nv.Length == 0 && !self._xamlVsmRecording) { self.RemoveXamlAttrEdit(capId, capP); }
                        else if (nv.Length > 0) { self.CommitXamlAttrEdit(capId, capP, nv); }
                        ke.Handled = true;
                    }
                };
                sub.AddChild(animFrame);
                boundCtrl = tb;
                boundKind = 0;
            } else {
                var sc = new NumericScrubber();
                sc.MinWidth = 48.0f;
                sc.Height = 22.0f;
                sc.Label = lbls[ci];
                sc.Minimum = mins[ci];
                sc.Maximum = maxs[ci];
                sc.Step = steps[ci];
                sc.Decimals = capDec;
                sc.PropertyPath = capP;
                sc.Value = isAuto ? (defs[ci] > 0.0f ? defs[ci] : 0.0f) : ParseUtil.ParseFloat(curV, defs[ci]);
                sc.AllowAutoReset = allowAutoBtn;
                sc.IsAutoPlaceholder = showAutoWord;
                sc.IsMixed = mixed;
                sc.ValueChanged += (object s, ValueEditLifecycleEventArgs ev) => {
                    if (self._suppressAnimInspectorSync) { return; }
                    if (ev.Phase == EditLifecyclePhase.Change) {
                        self.PreviewLiveAttrOnArtboard(capP, ev.NewValue, "");
                    }
                };
                sc.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                    if (self._suppressAnimInspectorSync) { return; }
                    self.CommitXamlAttrEdit(capId, capP, self.FormatScrubberAttrValue(ev.NewValue, capDec));
                };
                sc.AutoResetRequested += (object s, ValueEditLifecycleEventArgs ev) => {
                    if (self._suppressAnimInspectorSync) { return; }
                    self.RemoveXamlAttrEdit(capId, capP);
                };
                animFrame = this.WrapAnimatedInputFrame(sc);
                UIElement.SetGridColumn(animFrame, 0);
                sub.AddChild(animFrame);
                boundCtrl = sc;
                boundKind = 1;
            }

            if (allowAutoBtn) {
                var aBtn = this.MakeTinyButton("A", "Reset " + capP + " to Auto",
                    "Theme.Transparent",
                    isAuto ? "Theme.AccentHover" : "Theme.TextMuted", "");
                aBtn.Width = 18.0f;
                aBtn.Height = 22.0f;
                aBtn.FontSize = 10.5f;
                aBtn.Padding = new Thickness(0.0f);
                aBtn.BorderThickness = new Thickness(0.0f);
                this.BindThemeBorder(aBtn, "Theme.Transparent");
                this.MarkButtonLocalChrome(aBtn);
                aBtn.Click += (object s, RoutedEventArgs e) => {
                    self.RemoveXamlAttrEdit(capId, capP);
                };
                UIElement.SetGridColumn(aBtn, 1);
                sub.AddChild(aBtn);
            }

            string fbKey = isAuto ? this.FormatScrubberAttrValue(defs[ci], capDec) : curV;
            Border diam = animatable ? this.BuildKeyframeDiamondButton(elemId, capP, fbKey) : null;
            Border pg = this.BuildPropertyPegButton(elemId, capP, srcK, curV);
            StackPanel markerStrip = this.MakeAnimPegStrip(diam, pg);
            UIElement.SetGridColumn(markerStrip, allowAutoBtn ? 2 : 1);
            sub.AddChild(markerStrip);

            if (animatable && boundCtrl != null && boundKind >= 0) {
                this.RegisterAnimInspectorBinding(
                    capP, elemId, boundKind, boundCtrl, animFrame, diam, pg, null,
                    curV, defs[ci], isAuto, allowAutoBtn, capDec, srcK);
            }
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
            var committedRef = new string[0];
            committedRef.Push(origV);
            bool animatable = this.IsAnimatableXamlProp(capP);
            var sub = new Grid();
            sub.SetColumnDefinitions("28,*,Auto");
            sub.ColumnSpacing = 3.0f;
            UIElement.SetGridColumn(sub, ci == 0 ? 0 : 2);

            var lb = new TextBlock(lbls[ci]);
            lb.FontSize = 11.5f;
            lb.FontWeight = srcs[ci] != 0 ? "Bold" : "Normal";
            this.BindThemeForeground(lb, srcs[ci] != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
            lb.VerticalAlignment = VerticalAlignment.Center;
            UIElement.SetGridColumn(lb, 0);

            TextBox tb = this.MakeCompactXamlTextBox(origV, mixed ? "—" : phs[ci], 12.0f);
            string tipT = this.GetXamlPropInputTooltip(capP);
            if (tipT.Length > 0) {
                tb.SetToolTip(tipT);
                lb.SetToolTip(tipT);
            }
            Border animFrame = this.WrapAnimatedInputFrame(tb);
            UIElement.SetGridColumn(animFrame, 1);
            tb.KeyDown += (object s, KeyEventArgs ke) => {
                if (ke.Key == KeyCode.Enter) {
                    string nv = tb.Text == null ? "" : tb.Text.Trim();
                    if (nv.Length == 0 && committedRef[0].Length > 0 && !mixed && !self._xamlVsmRecording) {
                        committedRef[0] = "";
                        self.RemoveXamlAttrEdit(capId, capP);
                    } else if (nv != committedRef[0].Trim() && nv.Length > 0) {
                        committedRef[0] = nv;
                        self.CommitXamlAttrEdit(capId, capP, nv);
                    }
                    ke.Handled = true;
                } else if (ke.Key == KeyCode.Escape) {
                    tb.Text = committedRef[0];
                    if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.Focus(); }
                    ke.Handled = true;
                }
            };
            tb.LostFocus += (object s, RoutedEventArgs re) => {
                if (self._suppressAnimInspectorSync) { return; }
                string nv = tb.Text == null ? "" : tb.Text.Trim();
                string expectedV = committedRef[0];
                if (self.IsStoryboardLiveEvalActive()) {
                    string evV = "";
                    string evSb = "";
                    int evSt = self.TryEvalActiveStoryboardProperty(self.GetSelectedXamlElementName(), capP, ref evV, ref evSb);
                    if (evSt > 0 && evV.Length > 0) { expectedV = evV; }
                }
                if (nv != expectedV.Trim()) {
                    if (nv.Length == 0 && committedRef[0].Length > 0 && !mixed && !self._xamlVsmRecording) {
                        committedRef[0] = "";
                        self.RemoveXamlAttrEdit(capId, capP);
                    } else if (nv.Length > 0) {
                        committedRef[0] = nv;
                        self.CommitXamlAttrEdit(capId, capP, nv);
                    }
                }
            };

            Border diam = animatable ? this.BuildKeyframeDiamondButton(elemId, capP, origV) : null;
            Border pg = this.BuildPropertyPegButton(elemId, capP, srcs[ci], origV);
            StackPanel markerStrip = this.MakeAnimPegStrip(diam, pg);
            UIElement.SetGridColumn(markerStrip, 2);

            if (animatable) {
                this.RegisterAnimInspectorBinding(
                    capP, elemId, 0, tb, animFrame, diam, pg, null,
                    origV, 0.0f, origV.Length == 0, false, 2, srcs[ci]);
            }

            sub.AddChild(lb);
            sub.AddChild(animFrame);
            sub.AddChild(markerStrip);
            grid.AddChild(sub);
        }
        return grid;
    }

    public Grid MakeSegmentedEnumRow(int elemId, string labelTxt, string propName, string[] values, string[] shortLabels, string defaultFallback) {
        string curVal = this.FindStagedXamlPropVal(propName, "");
        int srcKind = this.FindStagedXamlPropSource(propName);
        if (curVal != null && curVal.StartsWith("{")) {
            return this.MakeBlendPropRow(elemId, propName, curVal, srcKind);
        }
        var self = this;
        int capId = elemId;
        string capProp = propName;
        bool mixed = this.IsXamlPropMixed(propName);
        string activeVal = mixed ? "" : (curVal.Length > 0 ? curVal : defaultFallback);

        var row = new Grid();
        row.SetColumnDefinitions("88,*,Auto");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock(labelTxt);
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        lbl.SetToolTip(propName);
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);

        var segWrap = new Border();
        segWrap.CornerRadius = new CornerRadius(3.0f);
        segWrap.BorderThickness = new Thickness(1.0f);
        segWrap.Padding = new Thickness(1.0f);
        this.BindThemeBackground(segWrap, "Theme.BgCanvas");
        this.BindThemeBorder(segWrap, "Theme.Border");
        UIElement.SetGridColumn(segWrap, 1);

        var segGrid = new Grid();
        string colSpec = "";
        for (int i = 0; i < values.Length; i += 1) {
            if (i > 0) { colSpec = colSpec + ","; }
            colSpec = colSpec + "*";
        }
        segGrid.SetColumnDefinitions(colSpec);
        segGrid.ColumnSpacing = 1.0f;

        for (int vi = 0; vi < values.Length && vi < shortLabels.Length; vi += 1) {
            string capV = values[vi];
            bool isOn = !mixed && (activeVal == capV);
            var b = new Border();
            b.Height = 22.0f;
            b.Padding = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);
            b.CornerRadius = new CornerRadius(2.0f);
            b.BorderThickness = new Thickness(0.0f);
            this.BindThemeBackground(b, isOn ? "Theme.AccentSubtle" : "Theme.Transparent");
            this.BindThemeBorder(b, "Theme.Transparent");
            var bLbl = new TextBlock(shortLabels[vi]);
            bLbl.FontSize = 11.5f;
            bLbl.HorizontalAlignment = HorizontalAlignment.Center;
            bLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(bLbl, isOn ? "Theme.AccentHover" : "Theme.TextSecondary");
            b.Child = bLbl;
            UIElement.SetGridColumn(b, vi);
            b.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                self.CommitXamlAttrEdit(capId, capProp, capV);
                if (e != null) { e.Handled = true; }
            };
            segGrid.AddChild(b);
        }
        segWrap.Child = segGrid;

        Border peg = this.BuildPropertyPegButton(elemId, propName, srcKind, curVal);
        var markerStrip = new StackPanel();
        markerStrip.Orientation = Orientation.Horizontal;
        markerStrip.Spacing = 2.0f;
        markerStrip.VerticalAlignment = VerticalAlignment.Center;
        if (propName == "Visibility") {
            markerStrip.AddChild(this.MakeBindingPillButton(elemId, propName, curVal));
        }
        markerStrip.AddChild(peg);
        UIElement.SetGridColumn(markerStrip, 2);

        row.AddChild(lbl);
        row.AddChild(segWrap);
        row.AddChild(markerStrip);
        return row;
    }

    public Grid MakeIconEnumRow(int elemId, string labelTxt, string propName, string[] values, string[] iconNames, string[] tooltips, string defaultFallback) {
        string curVal = this.FindStagedXamlPropVal(propName, "");
        int srcKind = this.FindStagedXamlPropSource(propName);
        if (curVal != null && curVal.StartsWith("{")) {
            return this.MakeBlendPropRow(elemId, propName, curVal, srcKind);
        }
        var self = this;
        int capId = elemId;
        string capProp = propName;
        bool mixed = this.IsXamlPropMixed(propName);
        string activeVal = mixed ? "" : (curVal.Length > 0 ? curVal : defaultFallback);

        var row = new Grid();
        row.SetColumnDefinitions("88,*,Auto");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock(labelTxt);
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        lbl.SetToolTip(propName);
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);

        var segWrap = new Border();
        segWrap.CornerRadius = new CornerRadius(3.0f);
        segWrap.BorderThickness = new Thickness(1.0f);
        segWrap.Padding = new Thickness(1.0f);
        this.BindThemeBackground(segWrap, "Theme.BgCanvas");
        this.BindThemeBorder(segWrap, "Theme.Border");
        UIElement.SetGridColumn(segWrap, 1);

        var segGrid = new Grid();
        string colSpec = "";
        for (int i = 0; i < values.Length; i += 1) {
            if (i > 0) { colSpec = colSpec + ","; }
            colSpec = colSpec + "*";
        }
        segGrid.SetColumnDefinitions(colSpec);
        segGrid.ColumnSpacing = 1.0f;

        for (int vi = 0; vi < values.Length && vi < iconNames.Length; vi += 1) {
            string capV = values[vi];
            bool isOn = !mixed && (activeVal == capV);
            var b = new Border();
            b.Height = 22.0f;
            b.CornerRadius = new CornerRadius(2.0f);
            b.BorderThickness = new Thickness(0.0f);
            this.BindThemeBackground(b, isOn ? "Theme.AccentSubtle" : "Theme.Transparent");
            this.BindThemeBorder(b, "Theme.Transparent");
            if (tooltips != null && vi < tooltips.Length) {
                b.SetToolTip(tooltips[vi]);
            }
            Path ic = this.MakeVectorIcon(iconNames[vi], 12.0f,
                isOn ? "Theme.AccentHover" : "Theme.TextSecondary");
            ic.HorizontalAlignment = HorizontalAlignment.Center;
            ic.VerticalAlignment = VerticalAlignment.Center;
            b.Child = ic;
            UIElement.SetGridColumn(b, vi);
            b.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                self.CommitXamlAttrEdit(capId, capProp, capV);
                if (e != null) { e.Handled = true; }
            };
            segGrid.AddChild(b);
        }
        segWrap.Child = segGrid;

        Border peg = this.BuildPropertyPegButton(elemId, propName, srcKind, curVal);
        UIElement.SetGridColumn(peg, 2);

        row.AddChild(lbl);
        row.AddChild(segWrap);
        row.AddChild(peg);
        return row;
    }

    public Grid MakeCompactBoolRow(int elemId, string labelTxt, string propName, string curVal, int srcKind, bool mixed) {
        if (curVal != null && curVal.StartsWith("{")) {
            return this.MakeBlendPropRow(elemId, propName, curVal, srcKind);
        }
        var self = this;
        int capId = elemId;
        string capProp = propName;
        bool isTrue = !mixed && (curVal == "True" || curVal == "true" || curVal == "1" || curVal == "Wrap");
        string trueVal = propName == "TextWrapping" ? "Wrap" : "True";
        string falseVal = propName == "TextWrapping" ? "NoWrap" : "False";

        var row = new Grid();
        row.SetColumnDefinitions("88,*,Auto");
        row.ColumnSpacing = 4.0f;

        string dispLbl = (labelTxt == propName) ? this.FormatXamlPropDisplayLabel(propName) : labelTxt;
        var lbl = new TextBlock(dispLbl);
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        lbl.SetToolTip(propName);
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);

        var cb = new CheckBox();
        cb.IsChecked = isTrue;
        cb.SetContent(mixed ? "— (Mixed)" : (isTrue ? trueVal : falseVal));
        cb.FontSize = 12.0f;
        cb.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(cb, isTrue ? "Theme.TextPrimary" : "Theme.TextMuted");
        cb.Checked += (object s, RoutedEventArgs e) => { self.CommitXamlAttrEdit(capId, capProp, trueVal); };
        cb.Unchecked += (object s, RoutedEventArgs e) => { self.CommitXamlAttrEdit(capId, capProp, falseVal); };
        UIElement.SetGridColumn(cb, 1);

        Border peg = this.BuildPropertyPegButton(elemId, propName, srcKind, curVal);
        var markerStrip = new StackPanel();
        markerStrip.Orientation = Orientation.Horizontal;
        markerStrip.Spacing = 2.0f;
        markerStrip.VerticalAlignment = VerticalAlignment.Center;
        if (propName == "IsChecked" || propName == "IsExpanded" || propName == "IsIndeterminate") {
            markerStrip.AddChild(this.MakeBindingPillButton(elemId, propName, curVal));
        }
        markerStrip.AddChild(peg);
        UIElement.SetGridColumn(markerStrip, 2);

        row.AddChild(lbl);
        row.AddChild(cb);
        row.AddChild(markerStrip);
        return row;
    }

    public Grid MakeDualBoolToggleRow(int elemId, string lblA, string propA, bool defA, string lblB, string propB, bool defB) {
        var self = this;
        int capId = elemId;
        var grid = new Grid();
        grid.SetColumnDefinitions("*,6,*");

        string[] props = new string[2]; props[0] = propA; props[1] = propB;
        string[] lbls = new string[2]; lbls[0] = lblA; lbls[1] = lblB;
        bool[] defs = new bool[2]; defs[0] = defA; defs[1] = defB;

        for (int ci = 0; ci < 2; ci += 1) {
            string capP = props[ci];
            string defStr = defs[ci] ? "True" : "False";
            string rawV = this.FindStagedXamlPropVal(capP, "");
            int srcK = this.FindStagedXamlPropSource(capP);
            bool mixed = this.IsXamlPropMixed(capP);
            string effV = rawV.Length > 0 ? rawV : defStr;
            bool isOn = !mixed && (effV == "True" || effV == "true" || effV == "1");

            var sub = new Grid();
            sub.SetColumnDefinitions("*,Auto");
            sub.ColumnSpacing = 3.0f;
            UIElement.SetGridColumn(sub, ci == 0 ? 0 : 2);

            var cb = new CheckBox();
            cb.IsChecked = isOn;
            cb.SetContent(mixed ? (lbls[ci] + " (—)") : lbls[ci]);
            cb.FontSize = 11.5f;
            cb.VerticalAlignment = VerticalAlignment.Center;
            cb.SetToolTip(capP);
            this.BindThemeForeground(cb, srcK != 0 ? "Theme.TextPrimary" : "Theme.TextSecondary");
            cb.Checked += (object s, RoutedEventArgs e) => { self.CommitXamlAttrEdit(capId, capP, "True"); };
            cb.Unchecked += (object s, RoutedEventArgs e) => { self.CommitXamlAttrEdit(capId, capP, "False"); };
            UIElement.SetGridColumn(cb, 0);

            Border pg = this.BuildPropertyPegButton(elemId, capP, srcK, rawV);
            UIElement.SetGridColumn(pg, 1);

            sub.AddChild(cb);
            sub.AddChild(pg);
            grid.AddChild(sub);
        }
        return grid;
    }

    public Grid MakeDropdownEnumRow(int elemId, string propName, string enumCsv, string curVal, int srcKind, bool mixed) {
        if (curVal != null && curVal.StartsWith("{")) {
            return this.MakeBlendPropRow(elemId, propName, curVal, srcKind);
        }
        var self = this;
        int capId = elemId;
        string capProp = propName;
        bool animatable = this.IsAnimatableXamlProp(propName);
        string[] opts = enumCsv.Split(",");
        var cleanOpts = new string[0];
        for (int i = 0; i < opts.Length; i += 1) {
            string tok = opts[i].Trim();
            if (tok.Length > 0) { cleanOpts.Push(tok); }
        }

        var row = new Grid();
        row.SetColumnDefinitions("88,*,Auto");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock(this.FormatXamlPropDisplayLabel(propName));
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        lbl.SetToolTip(propName);
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);

        string disp = mixed ? "— (Mixed)" : (curVal != null && curVal.Length > 0 ? curVal : (cleanOpts.Length > 0 ? cleanOpts[0] : "Default"));
        var dropBtn = this.MakeTinyButton("", "Choose " + propName + " Value", "Theme.BgInput", "Theme.TextPrimary", "");
        dropBtn.Height = 24.0f;
        dropBtn.HorizontalContentAlignment = HorizontalAlignment.Stretch;
        dropBtn.Padding = new Thickness(6.0f, 1.0f, 5.0f, 1.0f);
        var dropGrid = new Grid();
        dropGrid.SetColumnDefinitions("*,12");
        dropGrid.IsHitTestVisible = false;
        var dropTxt = new TextBlock(disp);
        dropTxt.FontSize = 12.0f;
        dropTxt.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(dropTxt, mixed ? "Theme.TextMuted" : (srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextSecondary"));
        UIElement.SetGridColumn(dropTxt, 0);
        Path dropChev = this.MakeVectorIcon("chevron_down", 8.5f, "Theme.TextMuted");
        UIElement.SetGridColumn(dropChev, 1);
        dropGrid.AddChild(dropTxt);
        dropGrid.AddChild(dropChev);
        dropBtn.SetContent(dropGrid);
        this.MarkButtonLocalChrome(dropBtn);
        string[] capCleanOpts = cleanOpts;
        dropBtn.Click += (object s, RoutedEventArgs e) => {
            if (self._activeEnumDropMenu != null && self._activeEnumDropMenu.IsOpen &&
                self.IsSameElement(self._activeEnumDropMenu.PlacementTarget, dropBtn)) {
                self._activeEnumDropMenu.IsOpen = false;
                return;
            }
            if (self._activeEnumDropMenu != null) {
                self._activeEnumDropMenu.IsOpen = false;
                self._activeEnumDropMenu.DisposeSubtree();
                self._activeEnumDropMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);
            for (int oi = 0; oi < capCleanOpts.Length; oi += 1) {
                string capOpt = capCleanOpts[oi];
                var mi = new MenuItem(capOpt);
                mi.Click += (object s2, RoutedEventArgs e2) => {
                    self.CommitXamlAttrEdit(capId, capProp, capOpt);
                };
                cm.AddItem(mi);
            }
            self._activeEnumDropMenu = cm;
            cm.PlacementTarget = dropBtn;
            cm.IsOpen = true;
        };
        Border animFrame = this.WrapAnimatedInputFrame(dropBtn);
        UIElement.SetGridColumn(animFrame, 1);

        Border diam = animatable ? this.BuildKeyframeDiamondButton(elemId, propName, disp) : null;
        Border peg = this.BuildPropertyPegButton(elemId, propName, srcKind, curVal);
        StackPanel markerStrip = this.MakeAnimPegStrip(diam, peg);
        UIElement.SetGridColumn(markerStrip, 2);

        if (animatable) {
            this.RegisterAnimInspectorBinding(
                propName, elemId, 2, dropBtn, animFrame, diam, peg, dropTxt,
                disp, 0.0f, curVal == null || curVal.Length == 0, false, 0, srcKind);
        }

        row.AddChild(lbl);
        row.AddChild(animFrame);
        row.AddChild(markerStrip);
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
        sc.IsCompact = true;
        sc.MinWidth = 40.0f;
        sc.Width = 50.0f;
        sc.Height = 22.0f;
        sc.Label = sideBadges[sideIdx];
        sc.LabelBrush = this.ThemeBrush("Theme.TextMuted");
        sc.Minimum = -2048.0f;
        sc.Maximum = 2048.0f;
        sc.Step = 1.0f;
        sc.Decimals = 0;
        sc.PropertyPath = attrName + "." + sideNames[sideIdx];
        sc.Value = initSideVal;
        sc.IsMixed = mixed;
        sc.HorizontalAlignment = HorizontalAlignment.Center;
        sc.VerticalAlignment = VerticalAlignment.Center;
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
            this._xamlInspectorGradientDragX = pt.X;
            this.SyncSelectedGradientStopControls();
            this._xamlGradPreviewBar.CaptureMouse();
            this._xamlGradPreviewBar.InvalidateDraw();
            e.Handled = true;
            return;
        }

        if (this._xamlInspectorGradientState == "edit") { e.Handled = true; return; }
        // For a new brush only, click empty space to add a sampled stop.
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
        if (Math.Absf(pt.X - this._xamlInspectorGradientDragX) < 1.0f) { return; }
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
    public void SetXamlInspTopMode(string mode) {
        this._xamlInspTopMode = (mode == "Events" || mode == "Interactions") ? "Events" : "Properties";
    }

    public Border BuildXamlInspectorTopHeaderCard(string safeTag, int elemId, int line1) {
        var self = this;
        var card = this.MakeCtxCardBorder();
        card.Padding = new Thickness(4.0f, 3.0f, 4.0f, 3.0f);
        var stack = new StackPanel();
        stack.Orientation = Orientation.Vertical;
        stack.Spacing = 4.0f;

        // Clean 2-tab Inspector Bar: [ Properties | Interactions ] (Noesis Studio / Blend)
        var topRow = new Grid();
        topRow.SetColumnDefinitions("*,*");
        topRow.ColumnSpacing = 4.0f;
        bool isProps = (this._xamlInspTopMode != "Events");
        bool isEvents = (this._xamlInspTopMode == "Events");

        var btnProps = this.MakeTinyButton("", "Inspect & Edit Element Properties",
            "Theme.Transparent",
            isProps ? "Theme.TextPrimary" : "Theme.TextMuted", "");
        btnProps.Name = "XamlInspectorPropertiesTab";
        btnProps.Height = 24.0f;
        btnProps.CornerRadius = new CornerRadius(0.0f);
        btnProps.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 2.0f);
        this.BindThemeBorder(btnProps, isProps ? "Theme.Accent" : "Theme.Transparent");
        this.SetIconChipContent(btnProps, "sliders", this.LocText("TabInspProperties", "Properties"),
            isProps ? "Theme.AccentHover" : "Theme.TextMuted",
            isProps ? "Theme.TextPrimary" : "Theme.TextMuted", 11.5f);
        this.MarkButtonLocalChrome(btnProps);
        btnProps.Click += (object s, RoutedEventArgs e) => {
            self._xamlInspTopMode = "Properties";
            self.RebuildBlendXamlInspector(safeTag, elemId, line1);
        };
        UIElement.SetGridColumn(btnProps, 0);

        var btnEvents = this.MakeTinyButton("", "Inspect Triggers, Behaviors & Routed Events",
            "Theme.Transparent",
            isEvents ? "Theme.TextPrimary" : "Theme.TextMuted", "");
        btnEvents.Name = "XamlInspectorInteractionsTab";
        btnEvents.Height = 24.0f;
        btnEvents.CornerRadius = new CornerRadius(0.0f);
        btnEvents.BorderThickness = new Thickness(0.0f, 0.0f, 0.0f, 2.0f);
        this.BindThemeBorder(btnEvents, isEvents ? "Theme.Accent" : "Theme.Transparent");
        this.SetIconChipContent(btnEvents, "bolt", this.LocText("TabInspInteractions", "Interactions"),
            isEvents ? "Theme.AccentHover" : "Theme.TextMuted",
            isEvents ? "Theme.TextPrimary" : "Theme.TextMuted", 11.5f);
        this.MarkButtonLocalChrome(btnEvents);
        btnEvents.Click += (object s, RoutedEventArgs e) => {
            self._xamlInspTopMode = "Events";
            self.RebuildBlendXamlInspector(safeTag, elemId, line1);
        };
        UIElement.SetGridColumn(btnEvents, 1);

        // Kept non-null & detached so legacy sample-data badge refreshers remain safe
        this._btnXamlSampleDataChip = this.MakeIconButton("database", "", "Theme.Transparent", "Theme.TextMuted", "");
        this._xamlSampleDatasetBadge = new TextBlock("");
        this._xamlSampleDatasetBadge.Visibility = Visibility.Collapsed;

        topRow.AddChild(btnProps);
        topRow.AddChild(btnEvents);
        stack.AddChild(topRow);
        this.RefreshXamlSampleDataBadgeVisuals();

        this._xamlInspRecBanner = new Border();
        this._xamlInspRecBanner.CornerRadius = new CornerRadius(3.0f);
        this._xamlInspRecBanner.Padding = new Thickness(5.0f, 3.0f, 4.0f, 3.0f);
        this._xamlInspRecBanner.BorderThickness = new Thickness(1.0f);
        this._xamlInspRecBanner.ClipToBounds = true;
        this.BindThemeBackground(this._xamlInspRecBanner, "Theme.RecBannerBg");
        this.BindThemeBorder(this._xamlInspRecBanner, "Theme.AnimKeyBorder");

        var recGrid = new Grid();
        recGrid.SetColumnDefinitions("10,*,Auto");
        recGrid.ColumnSpacing = 4.0f;

        Path recDot = this.MakeVectorIcon("record_dot", 8.0f, "Theme.TextOnAccent");
        recDot.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(recDot, 0);

        string recStateLbl = this.BuildRecordingStateLabel();
        string recTimeLbl = this.FormatFixed2(this._xamlSbPlayheadSec) + "s";
        var recTextClip = new Border();
        recTextClip.ClipToBounds = true;
        recTextClip.VerticalAlignment = VerticalAlignment.Center;
        recTextClip.BorderThickness = new Thickness(0.0f);
        this.BindThemeBackground(recTextClip, "Theme.Transparent");
        this._xamlInspRecBannerText = new TextBlock(this.FormatCompactRecBannerText(recStateLbl, recTimeLbl));
        this._xamlInspRecBannerText.FontSize = 11.5f;
        this._xamlInspRecBannerText.FontWeight = "Bold";
        this._xamlInspRecBannerText.VerticalAlignment = VerticalAlignment.Center;
        this._xamlInspRecBannerText.ClipToBounds = true;
        this.BindThemeForeground(this._xamlInspRecBannerText, "Theme.TextOnAccent");
        recTextClip.Child = this._xamlInspRecBannerText;
        UIElement.SetGridColumn(recTextClip, 1);

        var btnStopRec = this.MakeTinyButton("Stop", "Stop Recording and Restore Base/Local Values", "Theme.Transparent", "Theme.TextOnAccent", "");
        btnStopRec.Width = 44.0f;
        btnStopRec.Height = 22.0f;
        btnStopRec.FontSize = 11.5f;
        btnStopRec.FontWeight = "Bold";
        btnStopRec.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        btnStopRec.CornerRadius = new CornerRadius(2.0f);
        btnStopRec.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(btnStopRec, "Theme.BgSurface");
        this.BindThemeBorder(btnStopRec, "Theme.BorderStrong");
        this.MarkButtonLocalChrome(btnStopRec);
        btnStopRec.Click += (object s, RoutedEventArgs e) => {
            self.SetXamlVsmRecording(false);
        };
        UIElement.SetGridColumn(btnStopRec, 2);

        recGrid.AddChild(recDot);
        recGrid.AddChild(recTextClip);
        recGrid.AddChild(btnStopRec);
        this._xamlInspRecBanner.Child = recGrid;
        this._xamlInspRecBanner.SetToolTip("Recording: " + recStateLbl + " @ " + recTimeLbl);
        this._xamlInspRecBanner.Visibility = this._xamlVsmRecording ? Visibility.Visible : Visibility.Collapsed;
        stack.AddChild(this._xamlInspRecBanner);

        card.Child = stack;
        return card;
    }

    public string FormatCompactRecBannerText(string stateLabel, string timeLabel) {
        string sLbl = (stateLabel != null && stateLabel.Length > 0) ? stateLabel : this.BuildRecordingStateLabel();
        string tLbl = (timeLabel != null && timeLabel.Length > 0) ? timeLabel : (this.FormatFixed2(this._xamlSbPlayheadSec) + "s");
        string compact = sLbl.Replace("CommonStates / ", "Common/")
                             .Replace("GameplayStates / ", "Gameplay/")
                             .Replace("FocusStates / ", "Focus/")
                             .Replace("CheckStates / ", "Check/")
                             .Replace(" / ", "/");
        if (compact.Length > 17) {
            compact = compact.Substring(0, 16) + "…";
        }
        return "REC: " + compact + " @ " + tLbl;
    }

    public void RefreshXamlInspectorRecordingBanner(bool recording, string stateLabel, string timeLabel) {
        string sLbl = (stateLabel != null && stateLabel.Length > 0) ? stateLabel : this.BuildRecordingStateLabel();
        string tLbl = (timeLabel != null && timeLabel.Length > 0) ? timeLabel : (this.FormatFixed2(this._xamlSbPlayheadSec) + "s");
        if (this._xamlInspRecBanner != null) {
            this._xamlInspRecBanner.Visibility = recording ? Visibility.Visible : Visibility.Collapsed;
            this._xamlInspRecBanner.SetToolTip("Recording: " + sLbl + " @ " + tLbl);
        }
        if (this._xamlInspRecBannerText != null) {
            this._xamlInspRecBannerText.Text = this.FormatCompactRecBannerText(sLbl, tLbl);
        }
    }

    // ========================================================================
    // Events Tab Builder (Vector Bolt Icon, Ellipsis Trimming, Bound-First & Filterable)
    // ========================================================================
    public bool IsPrimaryXamlEvent(string evName) {
        return evName == "Click" || evName == "Checked" || evName == "Unchecked" ||
               evName == "TextChanged" || evName == "ValueChanged" || evName == "SelectionChanged" ||
               evName == "Loaded" || evName == "Unloaded" || evName == "Activated" ||
               evName == "Closing" || evName == "Closed" || evName == "Expanded" || evName == "Collapsed";
    }

    public void AppendXamlEventsTabCards(string safeTag, int elemId) {
        var self = this;
        int capId = elemId;
        string fq = this._xamlInspFilterQuery == null ? "" : this._xamlInspFilterQuery.Trim().ToLower();

        // 1. Unified Triggers & Behaviors Card (moved here from bottom Animation dock!)
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle(this.LocText("XamlCatTriggersBehaviors", "Triggers & Behaviors")));
        var trigCard = this.MakeCtxCardBorder();
        this._xamlTriggersBody = new StackPanel();
        this._xamlTriggersBody.Orientation = Orientation.Vertical;
        this._xamlTriggersBody.Spacing = 4.0f;
        this._xamlTriggersBody.Visibility = Visibility.Visible;
        trigCard.Child = this._xamlTriggersBody;
        this._xamlPropsPanel.AddChild(trigCard);
        this.RebuildXamlTriggersUi();

        // 2. Routed Events (Code-Behind) Card
        string catInteractivity = this.LocText("XamlCatEventsCodeBehind", "Events (Code-Behind)");
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle(
            fq.Length > 0
                ? (catInteractivity + " — \"" + fq + "\"")
                : (catInteractivity + " (<" + safeTag + ">)")));
        var evCard = this.MakeCtxCardBorder();
        var evStack = new StackPanel();
        evStack.Orientation = Orientation.Vertical;
        evStack.Spacing = 4.0f;

        var rawNames = new string[0];
        var rawHandlers = new string[0];
        var rawLines = new int[0];

        if (this._xamlEventNames != null && this._xamlEventNames.Length > 0) {
            for (int i = 0; i < this._xamlEventNames.Length; i += 1) {
                rawNames.Push(this._xamlEventNames[i]);
                rawHandlers.Push(this._xamlEventHandlers[i]);
                rawLines.Push(this._xamlEventLines[i]);
            }
        } else {
            if (safeTag == "Button") { rawNames.Push("Click"); }
            if (safeTag == "CheckBox" || safeTag == "RadioButton") {
                rawNames.Push("Checked");
                rawNames.Push("Unchecked");
                rawNames.Push("Click");
            }
            if (safeTag == "TextBox") { rawNames.Push("TextChanged"); }
            if (safeTag == "Slider" || safeTag == "ProgressBar") { rawNames.Push("ValueChanged"); }
            if (safeTag == "ComboBox" || safeTag == "ListBox" || safeTag == "TreeView") { rawNames.Push("SelectionChanged"); }
            rawNames.Push("Loaded");
            rawNames.Push("MouseEnter");
            rawNames.Push("MouseLeave");
            rawNames.Push("MouseLeftButtonDown");
            for (int fi = 0; fi < rawNames.Length; fi += 1) {
                rawHandlers.Push(this.FindStagedXamlPropVal(rawNames[fi], ""));
                rawLines.Push(0);
            }
        }

        // Order: (0) Bound events first, (1) Primary lifecycle/control events, (2) Common input events
        // Filter out noisy Preview* events unless bound or explicitly searched
        var evNames = new string[0];
        var evHandlers = new string[0];
        var evLines = new int[0];
        for (int pass = 0; pass < 3; pass += 1) {
            for (int i = 0; i < rawNames.Length; i += 1) {
                string en = rawNames[i] == null ? "" : rawNames[i];
                string eh = rawHandlers[i] == null ? "" : rawHandlers[i];
                bool hasH = (eh.Length > 0);
                if (fq.Length > 0) {
                    if (!en.ToLower().Contains(fq) && !eh.ToLower().Contains(fq)) { continue; }
                } else if (!hasH && en.StartsWith("Preview")) {
                    continue;
                }
                int bucket = hasH ? 0 : (this.IsPrimaryXamlEvent(en) ? 1 : 2);
                if (bucket != pass) { continue; }
                evNames.Push(en);
                evHandlers.Push(eh);
                evLines.Push(rawLines[i]);
            }
        }

        string selElemName = this.GetSelectedXamlElementName();
        string stem = selElemName.Length > 0 ? selElemName : safeTag;

        if (evNames.Length == 0) {
            var emptyEv = new TextBlock(fq.Length > 0
                ? ("No routed events match \"" + fq + "\".")
                : ("No routed events available for <" + safeTag + ">."));
            emptyEv.FontSize = 11.5f;
            this.BindThemeForeground(emptyEv, "Theme.TextMuted");
            evStack.AddChild(emptyEv);
        }

        for (int ei = 0; ei < evNames.Length; ei += 1) {
            string capEv = evNames[ei];
            string curH = evHandlers[ei] == null ? "" : evHandlers[ei];
            int ln1 = evLines[ei];
            bool hasH = (curH.Length > 0);
            string suggested = "On" + stem + capEv;

            var row = new Grid();
            row.SetColumnDefinitions("108,*,Auto");
            row.ColumnSpacing = 4.0f;

            var lbl = new TextBlock(capEv);
            lbl.FontSize = 12.0f;
            lbl.FontWeight = hasH ? "Bold" : "Normal";
            lbl.TextTrimming = TextTrimming.CharacterEllipsis;
            lbl.VerticalAlignment = VerticalAlignment.Center;
            lbl.SetToolTip(capEv + " — Routed Event on <" + safeTag + ">");
            this.BindThemeForeground(lbl, hasH ? "Theme.Warning" : "Theme.TextSecondary");
            UIElement.SetGridColumn(lbl, 0);

            TextBox hBox = this.MakeCompactXamlTextBox(curH, suggested, 12.0f);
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

            // Unified Handler Action Menu (Link Existing / Create New / Go to Code / Clear)
            string actTip = hasH
                ? ("Manage Handler '" + curH + "' (Go to Code, Switch Method, or Clear)")
                : ("Link Existing Method or Generate '" + suggested + "'");
            var btnEventAction = this.MakeIconButton(
                hasH ? "event_handler_bound" : "event_handler_add",
                actTip,
                hasH ? "Theme.AccentSubtle" : "Theme.BgInput",
                hasH ? "Theme.AccentHover" : "Theme.TextSecondary",
                "");
            btnEventAction.Width = 24.0f;
            btnEventAction.Height = 22.0f;
            this.SetPureIconButtonContent(
                btnEventAction,
                hasH ? "event_handler_bound" : "event_handler_add",
                hasH ? "Theme.AccentHover" : "Theme.TextSecondary",
                13.0f);
            this.MarkButtonLocalChrome(btnEventAction);
            btnEventAction.Click += (object s, RoutedEventArgs e) => {
                if (self._xamlEventLinkMenu != null && self._xamlEventLinkMenu.IsOpen &&
                    self.IsSameElement(self._xamlEventLinkMenu.PlacementTarget, btnEventAction)) {
                    self._xamlEventLinkMenu.IsOpen = false;
                    return;
                }
                if (self._xamlEventLinkMenu != null) {
                    self._xamlEventLinkMenu.IsOpen = false;
                    self._xamlEventLinkMenu.DisposeSubtree();
                    self._xamlEventLinkMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);

                string typed = (hBox.Text != null && hBox.Text.Trim().Length > 0) ? hBox.Text.Trim() : suggested;

                if (hasH) {
                    var miGoto = self.MakeStudioMenuItem("goto_code", "Go to " + curH, ln1 > 0 ? ("Ln " + EditorMath.IntToStr(ln1)) : "", false, false, "Theme.AccentHover");
                    miGoto.Click += (object s2, RoutedEventArgs e2) => {
                        string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                     self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                                     self.EncodePayloadPair("propPath", capEv) +
                                     self.EncodePayloadPair("textPayload", curH) +
                                     self.EncodePayloadPair("codeLine", EditorMath.IntToStr(ln1));
                        self.DispatchCommand("xaml_bind_event_handler", enc);
                    };
                    cm.AddItem(miGoto);
                    cm.AddItem(self.MakeStudioMenuSeparator());
                }

                int mCnt = self._xamlCodeBehindMethodNames != null ? self._xamlCodeBehindMethodNames.Length : 0;
                if (mCnt > 0) {
                    for (int miIdx = 0; miIdx < mCnt; miIdx += 1) {
                        string capMethod = self._xamlCodeBehindMethodNames[miIdx];
                        int capLine = (self._xamlCodeBehindMethodLines != null && miIdx < self._xamlCodeBehindMethodLines.Length) ? self._xamlCodeBehindMethodLines[miIdx] : 0;
                        bool isCur = (curH == capMethod);
                        string lnBadge = capLine > 0 ? ("Ln " + EditorMath.IntToStr(capLine)) : "";
                        var miEx = self.MakeStudioMenuItem("script", capMethod, lnBadge, true, isCur, isCur ? "Theme.AccentHover" : "Theme.TextSecondary");
                        miEx.Click += (object s2, RoutedEventArgs e2) => {
                            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                                         self.EncodePayloadPair("propPath", capEv) +
                                         self.EncodePayloadPair("textPayload", capMethod) +
                                         self.EncodePayloadPair("extra.linkOnly", "1");
                            self.DispatchCommand("xaml_bind_event_handler", enc);
                        };
                        cm.AddItem(miEx);
                    }
                    cm.AddItem(self.MakeStudioMenuSeparator());
                }

                string createTarget = (typed != curH) ? typed : suggested;
                var miCreate = self.MakeStudioMenuItem("add", "Create New: " + createTarget, "", false, false, "Theme.Success");
                miCreate.Click += (object s2, RoutedEventArgs e2) => {
                    string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                 self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                                 self.EncodePayloadPair("propPath", capEv) +
                                 self.EncodePayloadPair("textPayload", createTarget);
                    self.DispatchCommand("xaml_bind_event_handler", enc);
                };
                cm.AddItem(miCreate);

                if (hasH) {
                    var miClr = self.MakeStudioMenuItem("close", "Clear Event Binding", "", false, false, "Theme.Danger");
                    miClr.Click += (object s2, RoutedEventArgs e2) => {
                        self.RemoveXamlAttrEdit(capId, capEv);
                    };
                    cm.AddItem(miClr);
                }

                self._xamlEventLinkMenu = cm;
                cm.PlacementTarget = btnEventAction;
                cm.IsOpen = true;
            };
            UIElement.SetGridColumn(btnEventAction, 2);

            row.AddChild(lbl);
            row.AddChild(hBox);
            row.AddChild(btnEventAction);

            evStack.AddChild(row);
        }

        evCard.Child = evStack;
        this._xamlPropsPanel.AddChild(evCard);
    }

    public bool IsShapeXamlTag(string tag) {
        return tag == "Path" || tag == "Rectangle" || tag == "Ellipse" ||
               tag == "Line" || tag == "Polygon" || tag == "Polyline";
    }

    public bool IsContainerOnlyXamlTag(string tag) {
        return tag == "Grid" || tag == "StackPanel" || tag == "Canvas" ||
               tag == "WrapPanel" || tag == "DockPanel" || tag == "UniformGrid" ||
               tag == "Border" || tag == "ScrollViewer" || tag == "Viewbox" ||
               tag == "Image" || tag == "RenderTargetView" || this.IsShapeXamlTag(tag);
    }

    public bool SupportsPaddingXamlTag(string tag) {
        return tag == "Border" || tag == "Button" || tag == "RepeatButton" ||
               tag == "ToggleButton" || tag == "CheckBox" || tag == "RadioButton" ||
               tag == "TextBox" || tag == "PasswordBox" || tag == "Label" ||
               tag == "ComboBox" || tag == "ListBox" || tag == "ListView" ||
               tag == "TabControl" || tag == "TabItem" || tag == "GroupBox" ||
               tag == "Expander" || tag == "UserControl" || tag == "Page" ||
               tag == "Window" || tag == "ScrollViewer" || tag == "Grid" ||
               tag == "StackPanel" || tag == "DockPanel" || tag == "WrapPanel";
    }

    public bool SupportsBorderChromeXamlTag(string tag) {
        return tag == "Border" || tag == "Button" || tag == "RepeatButton" ||
               tag == "ToggleButton" || tag == "CheckBox" || tag == "RadioButton" ||
               tag == "TextBox" || tag == "PasswordBox" || tag == "ComboBox" ||
               tag == "ListBox" || tag == "ListView" || tag == "TabControl" ||
               tag == "GroupBox" || tag == "Expander" || tag == "ProgressBar" ||
               tag == "ScrollViewer" || tag == "Popup";
    }

    public bool SupportsCommandXamlTag(string tag) {
        return tag == "Button" || tag == "RepeatButton" || tag == "ToggleButton" ||
               tag == "CheckBox" || tag == "RadioButton" || tag == "MenuItem" ||
               tag == "Hyperlink";
    }

    public Grid MakePointPropRow(int elemId, string labelTxt, string propName, string curVal, int srcKind, float defX, float defY, float minV, float maxV, float stepV) {
        if (curVal != null && curVal.StartsWith("{")) {
            return this.MakeBlendPropRow(elemId, propName, curVal, srcKind);
        }
        var self = this;
        int capId = elemId;
        string capProp = propName;
        bool mixed = this.IsXamlPropMixed(propName);
        bool isAuto = !mixed && (curVal == null || curVal.Trim().Length == 0);
        float initX = defX;
        float initY = defY;
        if (!isAuto && !mixed) {
            string norm = curVal.Trim().Replace(" ", ",");
            string[] parts = norm.Split(",");
            var vals = new string[0];
            for (int i = 0; i < parts.Length; i += 1) {
                if (parts[i].Length > 0) { vals.Push(parts[i]); }
            }
            if (vals.Length >= 1) { initX = ParseUtil.ParseFloat(vals[0], defX); }
            if (vals.Length >= 2) { initY = ParseUtil.ParseFloat(vals[1], defY); }
            else if (vals.Length == 1) { initY = initX; }
        }
        var curXY = new float[0];
        curXY.Push(initX);
        curXY.Push(initY);

        var row = new Grid();
        row.SetColumnDefinitions("88,*,*,20,Auto");
        row.ColumnSpacing = 3.0f;

        string ptLbl = (labelTxt == propName) ? this.FormatXamlPropDisplayLabel(propName) : labelTxt;
        var lbl = new TextBlock(ptLbl);
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        string tip = this.GetXamlPropInputTooltip(propName);
        if (tip.Length > 0) { lbl.SetToolTip(tip); }
        UIElement.SetGridColumn(lbl, 0);
        row.AddChild(lbl);

        var axisLbls = new string[0];
        axisLbls.Push("X");
        axisLbls.Push("Y");
        for (int ai = 0; ai < 2; ai += 1) {
            int capAxis = ai;
            var sc = new NumericScrubber();
            sc.IsCompact = true;
            sc.MinWidth = 42.0f;
            sc.Height = 22.0f;
            sc.Label = axisLbls[ai];
            sc.Minimum = minV;
            sc.Maximum = maxV;
            sc.Step = stepV;
            sc.Decimals = 2;
            sc.PropertyPath = propName + "." + axisLbls[ai];
            sc.Value = curXY[ai];
            sc.AllowAutoReset = true;
            sc.IsAutoPlaceholder = isAuto;
            sc.IsMixed = mixed;
            sc.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                if (self._suppressAnimInspectorSync) { return; }
                curXY[capAxis] = ev.NewValue;
                string nextPt = self.FormatFixed2(curXY[0]) + "," + self.FormatFixed2(curXY[1]);
                self.CommitXamlAttrEdit(capId, capProp, nextPt);
            };
            sc.AutoResetRequested += (object s, ValueEditLifecycleEventArgs ev) => {
                if (self._suppressAnimInspectorSync) { return; }
                self.RemoveXamlAttrEdit(capId, capProp);
            };
            UIElement.SetGridColumn(sc, ai + 1);
            row.AddChild(sc);
        }

        var btnAuto = this.MakeTinyButton("A", "Reset " + propName + " to Default", "Theme.Transparent",
            isAuto ? "Theme.AccentHover" : "Theme.TextMuted", "");
        btnAuto.Width = 18.0f;
        btnAuto.Height = 22.0f;
        btnAuto.FontSize = 10.5f;
        btnAuto.Padding = new Thickness(0.0f);
        btnAuto.BorderThickness = new Thickness(0.0f);
        this.BindThemeBorder(btnAuto, "Theme.Transparent");
        this.MarkButtonLocalChrome(btnAuto);
        btnAuto.Click += (object s, RoutedEventArgs e) => {
            self.RemoveXamlAttrEdit(capId, capProp);
        };
        UIElement.SetGridColumn(btnAuto, 3);
        row.AddChild(btnAuto);

        Border peg = this.BuildPropertyPegButton(elemId, propName, srcKind, curVal);
        UIElement.SetGridColumn(peg, 4);
        row.AddChild(peg);
        return row;
    }

    public Grid MakeBrushSchemaRow(int elemId, string propName, string curVal, int srcKind) {
        var self = this;
        int capId = elemId;
        string capProp = propName;
        bool mixed = this.IsXamlPropMixed(propName);
        string origVal = mixed ? "" : (curVal == null ? "" : curVal);
        var committedRef = new string[0];
        committedRef.Push(origVal);

        var row = new Grid();
        row.SetColumnDefinitions("88,20,*,Auto");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock(this.FormatXamlPropDisplayLabel(propName));
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        lbl.SetToolTip(propName);
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);

        var swatch = new Border();
        swatch.Width = 20.0f;
        swatch.Height = 20.0f;
        swatch.CornerRadius = new CornerRadius(3.0f);
        swatch.BorderThickness = new Thickness(1.0f);
        swatch.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBorder(swatch, "Theme.BorderStrong");
        if (origVal.Length > 0 && origVal.StartsWith("#")) {
            swatch.Background = new SolidColorBrush(origVal);
        } else {
            this.BindThemeBackground(swatch, "Theme.BgInput");
        }
        swatch.SetToolTip("Pick quick color or theme resource for " + propName);
        swatch.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            if (self._xamlBrushQuickMenu != null && self._xamlBrushQuickMenu.IsOpen &&
                self.IsSameElement(self._xamlBrushQuickMenu.PlacementTarget, swatch)) {
                self._xamlBrushQuickMenu.IsOpen = false;
                if (e != null) { e.Handled = true; }
                return;
            }
            if (self._xamlBrushQuickMenu != null) {
                self._xamlBrushQuickMenu.IsOpen = false;
                self._xamlBrushQuickMenu.DisposeSubtree();
                self._xamlBrushQuickMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);
            var quickLbls = new string[0];
            var quickVals = new string[0];
            quickLbls.Push("Transparent"); quickVals.Push("#00000000");
            quickLbls.Push("White (#FFFFFFFF)"); quickVals.Push("#FFFFFFFF");
            quickLbls.Push("Surface (#FF1E293B)"); quickVals.Push("#FF1E293B");
            quickLbls.Push("Accent Blue (#FF007ACC)"); quickVals.Push("#FF007ACC");
            quickLbls.Push("Success Green (#FF3FB950)"); quickVals.Push("#FF3FB950");
            quickLbls.Push("Danger Red (#FFF14C4C)"); quickVals.Push("#FFF14C4C");
            quickLbls.Push("{DynamicResource Theme.Accent}"); quickVals.Push("{DynamicResource Theme.Accent}");
            quickLbls.Push("{DynamicResource Theme.BgPanel}"); quickVals.Push("{DynamicResource Theme.BgPanel}");
            quickLbls.Push("{DynamicResource Theme.TextPrimary}"); quickVals.Push("{DynamicResource Theme.TextPrimary}");
            for (int qi = 0; qi < quickLbls.Length; qi += 1) {
                if (qi == 6) { cm.AddItem(new Separator()); }
                string capV = quickVals[qi];
                var mi = new MenuItem(quickLbls[qi]);
                mi.Click += (object s2, RoutedEventArgs e2) => {
                    self.CommitXamlAttrEdit(capId, capProp, capV);
                };
                cm.AddItem(mi);
            }
            self._xamlBrushQuickMenu = cm;
            cm.PlacementTarget = swatch;
            cm.IsOpen = true;
            if (e != null) { e.Handled = true; }
        };
        UIElement.SetGridColumn(swatch, 1);

        TextBox box = this.MakeCompactXamlTextBox(origVal, mixed ? "— (Mixed)" : "#FFRRGGBB / Resource", 10.0f);
        box.SetToolTip(this.GetXamlPropInputTooltip(propName));
        box.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                string nv = box.Text == null ? "" : box.Text.Trim();
                if (nv.Length == 0 && committedRef[0].Length > 0 && !self._xamlVsmRecording) {
                    committedRef[0] = "";
                    self.RemoveXamlAttrEdit(capId, capProp);
                } else if (nv != committedRef[0].Trim() && nv.Length > 0) {
                    committedRef[0] = nv;
                    self.CommitXamlAttrEdit(capId, capProp, nv);
                }
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Escape) {
                box.Text = committedRef[0];
                if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.Focus(); }
                ke.Handled = true;
            }
        };
        box.LostFocus += (object s, RoutedEventArgs re) => {
            if (self._suppressAnimInspectorSync) { return; }
            string nv = box.Text == null ? "" : box.Text.Trim();
            if (nv != committedRef[0].Trim()) {
                if (nv.Length == 0 && committedRef[0].Length > 0 && !self._xamlVsmRecording) {
                    committedRef[0] = "";
                    self.RemoveXamlAttrEdit(capId, capProp);
                } else if (nv.Length > 0) {
                    committedRef[0] = nv;
                    self.CommitXamlAttrEdit(capId, capProp, nv);
                }
            }
        };
        UIElement.SetGridColumn(box, 2);

        Border peg = this.BuildPropertyPegButton(elemId, propName, srcKind, origVal);
        UIElement.SetGridColumn(peg, 3);

        row.AddChild(lbl);
        row.AddChild(swatch);
        row.AddChild(box);
        row.AddChild(peg);
        return row;
    }

    public Grid MakeThicknessSchemaRow(int elemId, string propName, string curVal, int srcKind) {
        if (curVal != null && curVal.StartsWith("{")) {
            return this.MakeBlendPropRow(elemId, propName, curVal, srcKind);
        }
        var row = new Grid();
        row.SetColumnDefinitions("88,*,*,*,*,Auto");
        row.ColumnSpacing = 2.0f;

        var lbl = new TextBlock(this.FormatXamlPropDisplayLabel(propName));
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        string tip = this.GetXamlPropInputTooltip(propName);
        if (tip.Length > 0) { lbl.SetToolTip(tip); }
        UIElement.SetGridColumn(lbl, 0);
        row.AddChild(lbl);

        string safeRaw = (curVal == null || curVal.Length == 0) ? "0,0,0,0" : curVal;
        for (int si = 0; si < 4; si += 1) {
            NumericScrubber sc = this.MakeMiniBoxSideScrubber(elemId, propName, safeRaw, si);
            sc.MinWidth = 30.0f;
            sc.Width = 0.0f;
            sc.HorizontalAlignment = HorizontalAlignment.Stretch;
            UIElement.SetGridColumn(sc, si + 1);
            row.AddChild(sc);
        }
        Border peg = this.BuildPropertyPegButton(elemId, propName, srcKind, curVal);
        UIElement.SetGridColumn(peg, 5);
        row.AddChild(peg);
        return row;
    }

    public Grid MakeRenderTransformRow(int elemId, string curVal, int srcKind) {
        var self = this;
        int capId = elemId;
        var wrap = new Grid();
        wrap.SetColumnDefinitions("*,22");
        wrap.ColumnSpacing = 3.0f;

        Grid baseRow = this.MakeBlendPropRow(elemId, "RenderTransform", curVal, srcKind);
        UIElement.SetGridColumn(baseRow, 0);

        var btnPresets = this.MakeIconButton("chevron_down", "RenderTransform Presets (None / rotate(deg))", "Theme.BgInput", "Theme.TextMuted", "");
        btnPresets.Width = 20.0f;
        btnPresets.Height = 22.0f;
        btnPresets.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(btnPresets, "Theme.BgInput");
        this.BindThemeBorder(btnPresets, "Theme.Border");
        this.MarkButtonLocalChrome(btnPresets);
        this.SetPureIconButtonContent(btnPresets, "chevron_down", "Theme.TextMuted", 8.5f);
        btnPresets.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlTransformMenu != null && self._xamlTransformMenu.IsOpen &&
                self.IsSameElement(self._xamlTransformMenu.PlacementTarget, btnPresets)) {
                self._xamlTransformMenu.IsOpen = false;
                return;
            }
            if (self._xamlTransformMenu != null) {
                self._xamlTransformMenu.IsOpen = false;
                self._xamlTransformMenu.DisposeSubtree();
                self._xamlTransformMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);
            var miNone = new MenuItem("None (Clear Transform)");
            miNone.Click += (object s2, RoutedEventArgs e2) => { self.RemoveXamlAttrEdit(capId, "RenderTransform"); };
            cm.AddItem(miNone);
            cm.AddItem(new Separator());
            var rts = new string[0];
            rts.Push("rotate(0)");
            rts.Push("rotate(45)");
            rts.Push("rotate(90)");
            rts.Push("rotate(180)");
            rts.Push("rotate(-45)");
            for (int ri = 0; ri < rts.Length; ri += 1) {
                string capRt = rts[ri];
                var mi = new MenuItem(capRt);
                mi.Click += (object s2, RoutedEventArgs e2) => { self.CommitXamlAttrEdit(capId, "RenderTransform", capRt); };
                cm.AddItem(mi);
            }
            self._xamlTransformMenu = cm;
            cm.PlacementTarget = btnPresets;
            cm.IsOpen = true;
        };
        UIElement.SetGridColumn(btnPresets, 1);

        wrap.AddChild(baseRow);
        wrap.AddChild(btnPresets);
        return wrap;
    }

    public bool IsFourSideValueAsymmetric(string raw) {
        if (raw == null || raw.Length == 0 || !raw.Contains(",")) { return false; }
        string s0 = this.ParseThicknessSide(raw, 0);
        string s1 = this.ParseThicknessSide(raw, 1);
        string s2 = this.ParseThicknessSide(raw, 2);
        string s3 = this.ParseThicknessSide(raw, 3);
        return !(s0 == s1 && s1 == s2 && s2 == s3);
    }

    public UIElement MakeLinkedFourSideRow(
        int elemId, string labelTxt, string propName, string curRaw, int srcKind,
        bool expanded, string toggleKind, string safeTag, int line1) {
        if (curRaw != null && curRaw.StartsWith("{")) {
            return this.MakeBlendPropRow(elemId, propName, curRaw, srcKind);
        }
        var self = this;
        int capId = elemId;
        string capProp = propName;
        string capToggle = toggleKind;
        bool asym = this.IsFourSideValueAsymmetric(curRaw);
        bool show4 = expanded || asym;
        string safeVal = (curRaw == null || curRaw.Length == 0) ? "0" : curRaw;

        var host = new StackPanel();
        host.Orientation = Orientation.Vertical;
        host.Spacing = 3.0f;

        var topRow = new Grid();
        topRow.SetColumnDefinitions(show4 ? "*,22,Auto" : "88,*,22,Auto");
        topRow.ColumnSpacing = 4.0f;

        var lbl = new TextBlock(labelTxt);
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        lbl.SetToolTip(this.GetXamlPropInputTooltip(propName));
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);
        topRow.AddChild(lbl);

        if (!show4) {
            float uniVal = ParseUtil.ParseFloat(this.ParseThicknessSide(safeVal, 0), 0.0f);
            var uniSc = new NumericScrubber();
            uniSc.Height = 22.0f;
            uniSc.Label = "≡";
            uniSc.Minimum = 0.0f;
            uniSc.Maximum = 512.0f;
            uniSc.Step = 1.0f;
            uniSc.Decimals = 0;
            uniSc.Value = uniVal;
            uniSc.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                self.CommitXamlAttrEdit(capId, capProp, EditorMath.IntToStr(EditorMath.RoundToInt(ev.NewValue)));
            };
            UIElement.SetGridColumn(uniSc, 1);
            topRow.AddChild(uniSc);
        }

        var btnMode = this.MakeIconButton(
            show4 ? "grid_view" : "chain_lock",
            show4 ? "Switch to Uniform Single-Value Scrubber" : "Expand 4 Independent Sides / Corners",
            show4 ? "Theme.BgToggleActive" : "Theme.BgInput",
            show4 ? "Theme.AccentHover" : "Theme.TextMuted", "");
        btnMode.Width = 22.0f;
        btnMode.Height = 22.0f;
        this.MarkButtonLocalChrome(btnMode);
        btnMode.Click += (object s, RoutedEventArgs e) => {
            if (capToggle == "padding") { self._xamlPaddingExpanded4 = !show4; }
            else if (capToggle == "radius") { self._xamlRadiusExpanded4 = !show4; }
            else if (capToggle == "border") { self._xamlBorderExpanded4 = !show4; }
            if (show4 && asym) {
                string u0 = self.ParseThicknessSide(safeVal, 0);
                self.CommitXamlAttrEdit(capId, capProp, u0);
            } else {
                self.RebuildBlendXamlInspector(safeTag, capId, line1);
            }
        };
        UIElement.SetGridColumn(btnMode, show4 ? 1 : 2);
        topRow.AddChild(btnMode);

        Border peg = this.BuildPropertyPegButton(elemId, propName, srcKind, curRaw);
        UIElement.SetGridColumn(peg, show4 ? 2 : 3);
        topRow.AddChild(peg);
        host.AddChild(topRow);

        if (show4) {
            var fourRow = new Grid();
            fourRow.SetColumnDefinitions("*,*,*,*");
            fourRow.ColumnSpacing = 3.0f;
            for (int si = 0; si < 4; si += 1) {
                NumericScrubber sideSc = this.MakeMiniBoxSideScrubber(elemId, propName, safeVal, si);
                sideSc.IsCompact = true;
                sideSc.MinWidth = 34.0f;
                sideSc.Width = 0.0f;
                sideSc.HorizontalAlignment = HorizontalAlignment.Stretch;
                UIElement.SetGridColumn(sideSc, si);
                fourRow.AddChild(sideSc);
            }
            host.AddChild(fourRow);
        }
        return host;
    }

    public Grid BuildBlend2DTransformWidget(int elemId) {
        var self = this;
        int capId = elemId;
        var root = new Grid();
        root.SetColumnDefinitions("*,56");
        root.ColumnSpacing = 6.0f;

        var leftCol = new StackPanel();
        leftCol.Orientation = Orientation.Vertical;
        leftCol.Spacing = 4.0f;
        UIElement.SetGridColumn(leftCol, 0);

        var trRow = new Grid();
        trRow.SetColumnDefinitions("*,4,*");
        var scTx = new NumericScrubber();
        scTx.Height = 22.0f; scTx.Label = "TX"; scTx.Minimum = -4096.0f; scTx.Maximum = 4096.0f; scTx.Step = 1.0f; scTx.Decimals = 0;
        scTx.Value = this._xamlXfTx;
        scTx.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
            self._xamlXfTx = ev.NewValue;
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.tx", self.FloatToStr(ev.NewValue)) +
                         self.BuildVsmRecordingExtraPayload();
            self.DispatchCommand("xaml_set_transform_2d", enc);
        };
        var scTy = new NumericScrubber();
        scTy.Height = 22.0f; scTy.Label = "TY"; scTy.Minimum = -4096.0f; scTy.Maximum = 4096.0f; scTy.Step = 1.0f; scTy.Decimals = 0;
        scTy.Value = this._xamlXfTy;
        scTy.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
            self._xamlXfTy = ev.NewValue;
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.ty", self.FloatToStr(ev.NewValue)) +
                         self.BuildVsmRecordingExtraPayload();
            self.DispatchCommand("xaml_set_transform_2d", enc);
        };
        UIElement.SetGridColumn(scTx, 0); UIElement.SetGridColumn(scTy, 2);
        trRow.AddChild(scTx); trRow.AddChild(scTy);
        leftCol.AddChild(trRow);

        var scRow = new Grid();
        scRow.SetColumnDefinitions("*,20,*");
        scRow.ColumnSpacing = 2.0f;
        var scSx = new NumericScrubber();
        scSx.Height = 22.0f; scSx.Label = "SX"; scSx.Minimum = 0.05f; scSx.Maximum = 10.0f; scSx.Step = 0.05f; scSx.Decimals = 2;
        scSx.Value = this._xamlXfSx;
        scSx.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
            self._xamlXfSx = ev.NewValue;
            if (self._xamlScaleUniformLock) { self._xamlXfSy = ev.NewValue; }
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.sx", self.FloatToStr(self._xamlXfSx)) +
                         self.EncodePayloadPair("extra.sy", self.FloatToStr(self._xamlXfSy)) +
                         self.BuildVsmRecordingExtraPayload();
            self.DispatchCommand("xaml_set_transform_2d", enc);
        };
        var btnLockSc = this.MakeIconButton("chain_lock", "Uniform Aspect Scale Lock",
            this._xamlScaleUniformLock ? "Theme.AccentSubtle" : "Theme.Transparent",
            this._xamlScaleUniformLock ? "Theme.AccentHover" : "Theme.TextMuted", "");
        btnLockSc.Width = 20.0f; btnLockSc.Height = 22.0f;
        this.MarkButtonLocalChrome(btnLockSc);
        btnLockSc.Click += (object s, RoutedEventArgs e) => {
            self._xamlScaleUniformLock = !self._xamlScaleUniformLock;
            self.RebuildBlendXamlInspector(self._xamlLastInspectedTag, capId, self._xamlLastInspectedLine1);
        };
        var scSy = new NumericScrubber();
        scSy.Height = 22.0f; scSy.Label = "SY"; scSy.Minimum = 0.05f; scSy.Maximum = 10.0f; scSy.Step = 0.05f; scSy.Decimals = 2;
        scSy.Value = this._xamlXfSy;
        scSy.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
            self._xamlXfSy = ev.NewValue;
            if (self._xamlScaleUniformLock) { self._xamlXfSx = ev.NewValue; }
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.sx", self.FloatToStr(self._xamlXfSx)) +
                         self.EncodePayloadPair("extra.sy", self.FloatToStr(self._xamlXfSy)) +
                         self.BuildVsmRecordingExtraPayload();
            self.DispatchCommand("xaml_set_transform_2d", enc);
        };
        UIElement.SetGridColumn(scSx, 0); UIElement.SetGridColumn(btnLockSc, 1); UIElement.SetGridColumn(scSy, 2);
        scRow.AddChild(scSx); scRow.AddChild(btnLockSc); scRow.AddChild(scSy);
        leftCol.AddChild(scRow);

        var rotSkewRow = new Grid();
        rotSkewRow.SetColumnDefinitions("*,3,*,3,*");
        var scRot = new NumericScrubber();
        scRot.IsCompact = true; scRot.MinWidth = 38.0f;
        scRot.Height = 22.0f; scRot.Label = "↻°"; scRot.Minimum = -360.0f; scRot.Maximum = 360.0f; scRot.Step = 1.0f; scRot.Decimals = 1;
        scRot.SetToolTip("Rotation Angle (deg)");
        scRot.Value = this._xamlAdornerAngleDeg;
        scRot.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
            self._xamlAdornerAngleDeg = ev.NewValue;
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.angleDeg", self.FloatToStr(ev.NewValue)) +
                         self.BuildVsmRecordingExtraPayload();
            self.DispatchCommand("xaml_set_transform_2d", enc);
        };
        var scKx = new NumericScrubber();
        scKx.IsCompact = true; scKx.MinWidth = 36.0f;
        scKx.Height = 22.0f; scKx.Label = "KX"; scKx.Minimum = -80.0f; scKx.Maximum = 80.0f; scKx.Step = 1.0f; scKx.Decimals = 1;
        scKx.SetToolTip("SkewX Angle (deg)");
        scKx.Value = this._xamlXfKx;
        scKx.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
            self._xamlXfKx = ev.NewValue;
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.kx", self.FloatToStr(ev.NewValue)) +
                         self.BuildVsmRecordingExtraPayload();
            self.DispatchCommand("xaml_set_transform_2d", enc);
        };
        var scKy = new NumericScrubber();
        scKy.IsCompact = true; scKy.MinWidth = 36.0f;
        scKy.Height = 22.0f; scKy.Label = "KY"; scKy.Minimum = -80.0f; scKy.Maximum = 80.0f; scKy.Step = 1.0f; scKy.Decimals = 1;
        scKy.SetToolTip("SkewY Angle (deg)");
        scKy.Value = this._xamlXfKy;
        scKy.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
            self._xamlXfKy = ev.NewValue;
            string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                         self.EncodePayloadPair("extra.ky", self.FloatToStr(ev.NewValue)) +
                         self.BuildVsmRecordingExtraPayload();
            self.DispatchCommand("xaml_set_transform_2d", enc);
        };
        UIElement.SetGridColumn(scRot, 0); UIElement.SetGridColumn(scKx, 2); UIElement.SetGridColumn(scKy, 4);
        rotSkewRow.AddChild(scRot); rotSkewRow.AddChild(scKx); rotSkewRow.AddChild(scKy);
        leftCol.AddChild(rotSkewRow);

        // Right Column: 3x3 Nine-Point RenderTransformOrigin Selector Grid
        var originCard = new Border();
        originCard.Width = 54.0f;
        originCard.Height = 54.0f;
        originCard.Padding = new Thickness(3.0f);
        originCard.CornerRadius = new CornerRadius(4.0f);
        originCard.BorderThickness = new Thickness(1.0f);
        originCard.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(originCard, "Theme.BgDeep");
        this.BindThemeBorder(originCard, "Theme.Border");
        originCard.SetToolTip("9-Point RenderTransformOrigin (Pivot)");
        var nineGrid = new Grid();
        nineGrid.SetRowDefinitions("*,*,*");
        nineGrid.SetColumnDefinitions("*,*,*");
        for (int ry = 0; ry < 3; ry += 1) {
            for (int cx = 0; cx < 3; cx += 1) {
                float pxVal = (float)cx * 0.5f;
                float pyVal = (float)ry * 0.5f;
                bool activeDot = (Math.Absf(this._xamlAdornerPivotX - pxVal) < 0.16f &&
                                  Math.Absf(this._xamlAdornerPivotY - pyVal) < 0.16f);
                var dotCell = new Border();
                dotCell.Margin = new Thickness(2.0f);
                dotCell.CornerRadius = new CornerRadius(2.5f);
                dotCell.BorderThickness = new Thickness(1.0f);
                this.BindThemeBackground(dotCell, activeDot ? "Theme.Accent" : "Theme.BgInput");
                this.BindThemeBorder(dotCell, activeDot ? "Theme.AccentHover" : "Theme.BorderSubtle");
                float capPx = pxVal;
                float capPy = pyVal;
                dotCell.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                    self._xamlAdornerPivotX = capPx;
                    self._xamlAdornerPivotY = capPy;
                    string encO = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                  self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                                  self.EncodePayloadPair("extra.pivotX", self.FloatToStr(capPx)) +
                                  self.EncodePayloadPair("extra.pivotY", self.FloatToStr(capPy));
                    self.DispatchCommand("xaml_set_transform_2d", encO);
                    if (e != null) { e.Handled = true; }
                };
                UIElement.SetGridRow(dotCell, ry);
                UIElement.SetGridColumn(dotCell, cx);
                nineGrid.AddChild(dotCell);
            }
        }
        originCard.Child = nineGrid;
        UIElement.SetGridColumn(originCard, 1);

        root.AddChild(leftCol);
        root.AddChild(originCard);
        return root;
    }

    public Grid MakeStylePickerRow(int elemId, string curVal, int srcKind) {
        var self = this;
        int capId = elemId;
        bool mixed = this.IsXamlPropMixed("Style");
        string origVal = mixed ? "" : (curVal == null ? "" : curVal);
        var committedRef = new string[0];
        committedRef.Push(origVal);

        var row = new Grid();
        row.SetColumnDefinitions("88,*,22,Auto");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock("Style");
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        lbl.SetToolTip(this.GetXamlPropInputTooltip("Style"));
        UIElement.SetGridColumn(lbl, 0);

        TextBox box = this.MakeCompactXamlTextBox(origVal, mixed ? "— (Mixed)" : "{StaticResource Key}", 12.0f);
        box.SetToolTip(this.GetXamlPropInputTooltip("Style"));
        box.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                string nv = box.Text == null ? "" : box.Text.Trim();
                if (nv.Length == 0 && committedRef[0].Length > 0 && !mixed) {
                    committedRef[0] = "";
                    self.RemoveXamlAttrEdit(capId, "Style");
                } else if (nv != committedRef[0] && nv.Length > 0) {
                    committedRef[0] = nv;
                    self.CommitXamlAttrEdit(capId, "Style", nv);
                }
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Escape) {
                box.Text = committedRef[0];
                if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.Focus(); }
                ke.Handled = true;
            }
        };
        box.LostFocus += (object s, RoutedEventArgs re) => {
            if (self._suppressAnimInspectorSync) { return; }
            string nv = box.Text == null ? "" : box.Text.Trim();
            if (nv != committedRef[0].Trim()) {
                if (nv.Length == 0 && committedRef[0].Length > 0 && !mixed) {
                    committedRef[0] = "";
                    self.RemoveXamlAttrEdit(capId, "Style");
                } else if (nv.Length > 0) {
                    committedRef[0] = nv;
                    self.CommitXamlAttrEdit(capId, "Style", nv);
                }
            }
        };
        UIElement.SetGridColumn(box, 1);

        var btnPick = this.MakeIconButton("chevron_down", "Pick Style Resource from Document / Project", "Theme.BgInput", "Theme.TextMuted", "");
        btnPick.Width = 22.0f;
        btnPick.Height = 24.0f;
        btnPick.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(btnPick, "Theme.BgInput");
        this.BindThemeBorder(btnPick, "Theme.Border");
        this.MarkButtonLocalChrome(btnPick);
        this.SetPureIconButtonContent(btnPick, "chevron_down", "Theme.TextMuted", 8.5f);
        btnPick.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlStylePickMenu != null && self._xamlStylePickMenu.IsOpen &&
                self.IsSameElement(self._xamlStylePickMenu.PlacementTarget, btnPick)) {
                self._xamlStylePickMenu.IsOpen = false;
                return;
            }
            if (self._xamlStylePickMenu != null) {
                self._xamlStylePickMenu.IsOpen = false;
                self._xamlStylePickMenu.DisposeSubtree();
                self._xamlStylePickMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);
            var miClear = new MenuItem("Default (Clear Style)");
            miClear.Click += (object s2, RoutedEventArgs e2) => { self.RemoveXamlAttrEdit(capId, "Style"); };
            cm.AddItem(miClear);
            if (self._xamlResKeys != null && self._xamlResKeys.Length > 0) {
                cm.AddItem(new Separator());
                int added = 0;
                for (int ri = 0; ri < self._xamlResKeys.Length && added < 20; ri += 1) {
                    string rk = self._xamlResKeys[ri];
                    string rKind = (self._xamlResKinds != null && ri < self._xamlResKinds.Length) ? self._xamlResKinds[ri] : "";
                    string rScope = (self._xamlResScopes != null && ri < self._xamlResScopes.Length) ? self._xamlResScopes[ri] : "Local";
                    if (rKind != null && rKind.Length > 0 && rKind != "Style" && !rk.Contains("Style")) { continue; }
                    string expr = "{StaticResource " + rk + "}";
                    string capExpr = expr;
                    var mi = new MenuItem("[" + rScope + "] " + rk);
                    mi.Click += (object s2, RoutedEventArgs e2) => { self.CommitXamlAttrEdit(capId, "Style", capExpr); };
                    cm.AddItem(mi);
                    added += 1;
                }
                if (added == 0) {
                    var miNone = new MenuItem("(No Style resources in scope)");
                    miNone.IsEnabled = false;
                    cm.AddItem(miNone);
                }
            }
            self._xamlStylePickMenu = cm;
            cm.PlacementTarget = btnPick;
            cm.IsOpen = true;
        };
        UIElement.SetGridColumn(btnPick, 2);

        Border peg = this.BuildPropertyPegButton(elemId, "Style", srcKind, origVal);
        UIElement.SetGridColumn(peg, 3);

        row.AddChild(lbl);
        row.AddChild(box);
        row.AddChild(btnPick);
        row.AddChild(peg);
        return row;
    }

    public Grid MakeCommandPickerRow(int elemId, string curVal, int srcKind) {
        // MakeBlendPropRow already renders aligned "88,*,Auto" with [Bind] pill + [▪] peg at right!
        return this.MakeBlendPropRow(elemId, "Command", curVal, srcKind);
    }

    public Grid MakeFontFamilyPresetRow(int elemId) {
        var self = this;
        int capId = elemId;
        string curVal = this.FindStagedXamlPropVal("FontFamily", "");
        int srcKind = this.FindStagedXamlPropSource("FontFamily");
        bool mixed = this.IsXamlPropMixed("FontFamily");
        string origVal = mixed ? "" : curVal;
        var committedRef = new string[0];
        committedRef.Push(origVal);

        var row = new Grid();
        row.SetColumnDefinitions("88,*,22,Auto");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock("FontFamily");
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);

        TextBox box = this.MakeCompactXamlTextBox(origVal, mixed ? "— (Mixed)" : "Segoe UI, Inter", 12.0f);
        box.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                string nv = box.Text == null ? "" : box.Text.Trim();
                if (nv.Length == 0 && committedRef[0].Length > 0 && !mixed) {
                    committedRef[0] = "";
                    self.RemoveXamlAttrEdit(capId, "FontFamily");
                } else if (nv != committedRef[0] && nv.Length > 0) {
                    committedRef[0] = nv;
                    self.CommitXamlAttrEdit(capId, "FontFamily", nv);
                }
                ke.Handled = true;
            } else if (ke.Key == KeyCode.Escape) {
                box.Text = committedRef[0];
                if (self.XamlAdornerCanvas != null) { self.XamlAdornerCanvas.Focus(); }
                ke.Handled = true;
            }
        };
        box.LostFocus += (object s, RoutedEventArgs re) => {
            if (self._suppressAnimInspectorSync) { return; }
            string nv = box.Text == null ? "" : box.Text.Trim();
            if (nv != committedRef[0].Trim()) {
                if (nv.Length == 0 && committedRef[0].Length > 0 && !mixed) {
                    committedRef[0] = "";
                    self.RemoveXamlAttrEdit(capId, "FontFamily");
                } else if (nv.Length > 0) {
                    committedRef[0] = nv;
                    self.CommitXamlAttrEdit(capId, "FontFamily", nv);
                }
            }
        };
        UIElement.SetGridColumn(box, 1);

        var btnFonts = this.MakeIconButton("chevron_down", "FontFamily Presets", "Theme.BgInput", "Theme.TextMuted", "");
        btnFonts.Width = 22.0f;
        btnFonts.Height = 24.0f;
        btnFonts.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(btnFonts, "Theme.BgInput");
        this.BindThemeBorder(btnFonts, "Theme.Border");
        this.MarkButtonLocalChrome(btnFonts);
        this.SetPureIconButtonContent(btnFonts, "chevron_down", "Theme.TextMuted", 8.5f);
        btnFonts.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlFontFamilyMenu != null && self._xamlFontFamilyMenu.IsOpen &&
                self.IsSameElement(self._xamlFontFamilyMenu.PlacementTarget, btnFonts)) {
                self._xamlFontFamilyMenu.IsOpen = false;
                return;
            }
            if (self._xamlFontFamilyMenu != null) {
                self._xamlFontFamilyMenu.IsOpen = false;
                self._xamlFontFamilyMenu.DisposeSubtree();
                self._xamlFontFamilyMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);
            var miDef = new MenuItem("Inherited (Clear FontFamily)");
            miDef.Click += (object s2, RoutedEventArgs e2) => { self.RemoveXamlAttrEdit(capId, "FontFamily"); };
            cm.AddItem(miDef);
            cm.AddItem(new Separator());
            string[] fPresets = new string[6];
            fPresets[0] = "Segoe UI";
            fPresets[1] = "Inter, Segoe UI";
            fPresets[2] = "Bahnschrift, Segoe UI";
            fPresets[3] = "JetBrains Mono, Consolas";
            fPresets[4] = "Cascadia Mono, Consolas";
            fPresets[5] = "Microsoft YaHei UI, Segoe UI";
            for (int fi = 0; fi < 6; fi += 1) {
                string capFf = fPresets[fi];
                var mi = new MenuItem(capFf);
                mi.Click += (object s2, RoutedEventArgs e2) => { self.CommitXamlAttrEdit(capId, "FontFamily", capFf); };
                cm.AddItem(mi);
            }
            self._xamlFontFamilyMenu = cm;
            cm.PlacementTarget = btnFonts;
            cm.IsOpen = true;
        };
        UIElement.SetGridColumn(btnFonts, 2);

        Border peg = this.BuildPropertyPegButton(elemId, "FontFamily", srcKind, origVal);
        UIElement.SetGridColumn(peg, 3);

        row.AddChild(lbl);
        row.AddChild(box);
        row.AddChild(btnFonts);
        row.AddChild(peg);
        return row;
    }

    public Grid MakeFontSizePresetRow(int elemId) {
        string curVal = this.FindStagedXamlPropVal("FontSize", "");
        int srcKind = this.FindStagedXamlPropSource("FontSize");
        if (curVal.StartsWith("{")) {
            return this.MakeBlendPropRow(elemId, "FontSize", curVal, srcKind);
        }
        var self = this;
        int capId = elemId;
        bool mixed = this.IsXamlPropMixed("FontSize");
        bool isAuto = !mixed && (curVal.Length == 0 || curVal == "Auto" || curVal == "NaN");
        bool animatable = this.IsAnimatableXamlProp("FontSize");

        var row = new Grid();
        row.SetColumnDefinitions("88,*,22,Auto");
        row.ColumnSpacing = 4.0f;

        var lbl = new TextBlock("FontSize");
        lbl.FontSize = 12.0f;
        lbl.FontWeight = srcKind != 0 ? "Bold" : "Normal";
        this.BindThemeForeground(lbl, srcKind != 0 ? "Theme.TextPrimary" : "Theme.TextMuted");
        lbl.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(lbl, 0);

        var sc = new NumericScrubber();
        sc.MinWidth = 52.0f;
        sc.Height = 24.0f;
        sc.Label = "F";
        sc.Minimum = 6.0f;
        sc.Maximum = 160.0f;
        sc.Step = 0.5f;
        sc.Decimals = 1;
        sc.PropertyPath = "FontSize";
        sc.Value = isAuto ? 12.0f : ParseUtil.ParseFloat(curVal, 12.0f);
        sc.AllowAutoReset = true;
        sc.IsMixed = mixed;
        sc.ValueChanged += (object s, ValueEditLifecycleEventArgs ev) => {
            if (self._suppressAnimInspectorSync) { return; }
            if (ev.Phase == EditLifecyclePhase.Change) {
                self.PreviewLiveAttrOnArtboard("FontSize", ev.NewValue, "");
            }
        };
        sc.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
            if (self._suppressAnimInspectorSync) { return; }
            self.CommitXamlAttrEdit(capId, "FontSize", self.FormatScrubberAttrValue(ev.NewValue, 1));
        };
        sc.AutoResetRequested += (object s, ValueEditLifecycleEventArgs ev) => {
            if (self._suppressAnimInspectorSync) { return; }
            self.RemoveXamlAttrEdit(capId, "FontSize");
        };
        Border animFrame = this.WrapAnimatedInputFrame(sc);
        UIElement.SetGridColumn(animFrame, 1);

        var btnFsPresets = this.MakeIconButton("chevron_down", "FontSize Presets (10..36)", "Theme.BgInput", "Theme.TextMuted", "");
        btnFsPresets.Width = 22.0f;
        btnFsPresets.Height = 24.0f;
        btnFsPresets.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(btnFsPresets, "Theme.BgInput");
        this.BindThemeBorder(btnFsPresets, "Theme.Border");
        this.MarkButtonLocalChrome(btnFsPresets);
        this.SetPureIconButtonContent(btnFsPresets, "chevron_down", "Theme.TextMuted", 8.5f);
        btnFsPresets.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlFontSizeMenu != null && self._xamlFontSizeMenu.IsOpen &&
                self.IsSameElement(self._xamlFontSizeMenu.PlacementTarget, btnFsPresets)) {
                self._xamlFontSizeMenu.IsOpen = false;
                return;
            }
            if (self._xamlFontSizeMenu != null) {
                self._xamlFontSizeMenu.IsOpen = false;
                self._xamlFontSizeMenu.DisposeSubtree();
                self._xamlFontSizeMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);
            string[] fsPresets = new string[9];
            fsPresets[0] = "10"; fsPresets[1] = "11"; fsPresets[2] = "12"; fsPresets[3] = "14";
            fsPresets[4] = "16"; fsPresets[5] = "18"; fsPresets[6] = "22"; fsPresets[7] = "28"; fsPresets[8] = "36";
            for (int fsi = 0; fsi < 9; fsi += 1) {
                string capFs = fsPresets[fsi];
                var mi = new MenuItem(capFs + " px");
                mi.Click += (object s2, RoutedEventArgs e2) => { self.CommitXamlAttrEdit(capId, "FontSize", capFs); };
                cm.AddItem(mi);
            }
            self._xamlFontSizeMenu = cm;
            cm.PlacementTarget = btnFsPresets;
            cm.IsOpen = true;
        };
        UIElement.SetGridColumn(btnFsPresets, 2);

        string fallbackKeyVal = isAuto ? "12" : curVal;
        Border diam = animatable ? this.BuildKeyframeDiamondButton(elemId, "FontSize", fallbackKeyVal) : null;
        Border peg = this.BuildPropertyPegButton(elemId, "FontSize", srcKind, curVal);
        StackPanel markerStrip = this.MakeAnimPegStrip(diam, peg);
        UIElement.SetGridColumn(markerStrip, 3);

        if (animatable) {
            this.RegisterAnimInspectorBinding(
                "FontSize", elemId, 1, sc, animFrame, diam, peg, null,
                curVal, 12.0f, isAuto, false, 1, srcKind);
        }

        row.AddChild(lbl);
        row.AddChild(animFrame);
        row.AddChild(btnFsPresets);
        row.AddChild(markerStrip);
        return row;
    }

    public bool IsCuratedForTag(string safeTag, string parentTag, string pn) {
        // 1. Universal Identity, Layout, Appearance & Transform properties always curated
        if (pn == "x:Name" || pn == "Visibility" || pn == "IsEnabled" || pn == "IsHitTestVisible" ||
            pn == "Margin" || pn == "Width" || pn == "Height" ||
            pn == "MinWidth" || pn == "MaxWidth" || pn == "MinHeight" || pn == "MaxHeight" ||
            pn == "HorizontalAlignment" || pn == "VerticalAlignment" ||
            pn == "Opacity" || pn == "BlendMode" || pn == "Glow" ||
            pn == "RenderTransform" || pn == "RenderTransformOrigin" ||
            pn == "ClipToBounds" || pn == "Effect" || pn == "Style" ||
            pn == "ToolTip" || pn == "Cursor") {
            return true;
        }
        if ((parentTag != null && parentTag.Length > 0) && pn == "Panel.ZIndex") { return true; }
        if (parentTag == "Grid" && (pn == "Grid.Row" || pn == "Grid.Column" || pn == "Grid.RowSpan" || pn == "Grid.ColumnSpan")) { return true; }
        if (parentTag == "Canvas" && (pn == "Canvas.Left" || pn == "Canvas.Top" || pn == "Canvas.Right" || pn == "Canvas.Bottom")) { return true; }
        if (parentTag == "DockPanel" && pn == "DockPanel.Dock") { return true; }

        if (this.SupportsPaddingXamlTag(safeTag) && pn == "Padding") { return true; }
        if (this.SupportsBorderChromeXamlTag(safeTag) && (pn == "CornerRadius" || pn == "BorderThickness")) { return true; }
        // Keep legacy unsupported Image/Border attributes in source only;
        // do not surface editable generic rows for them either.
        if ((safeTag == "Image" || safeTag == "Border") && pn == "NineSlice") { return true; }

        bool isBrushless = (safeTag == "Image" || safeTag == "RenderTargetView" || safeTag == "Viewbox");
        if (!isBrushless) {
            if (this.IsShapeXamlTag(safeTag)) {
                if (pn == "Fill" || pn == "Stroke") { return true; }
            } else if (this.IsContainerOnlyXamlTag(safeTag)) {
                if (pn == "Background" || pn == "BorderBrush") { return true; }
            } else {
                if (pn == "Background" || pn == "BorderBrush" || pn == "Foreground") { return true; }
            }
        }

        // 2. Tag-specific Primary Card properties
        if (safeTag == "Window" || safeTag == "UserControl" || safeTag == "Page") {
            if (pn == "FlowDirection" || pn == "d:DesignWidth" || pn == "d:DesignHeight") { return true; }
            if ((safeTag == "Window" || safeTag == "Page") && pn == "Title") { return true; }
        } else if (safeTag == "Grid") {
            if (pn == "RowSpacing" || pn == "ColumnSpacing" || pn == "ShowGridLines") { return true; }
        } else if (safeTag == "StackPanel") {
            if (pn == "Orientation" || pn == "Spacing") { return true; }
        } else if (safeTag == "WrapPanel") {
            if (pn == "Orientation" || pn == "Spacing" || pn == "ItemWidth" || pn == "ItemHeight") { return true; }
        } else if (safeTag == "DockPanel") {
            if (pn == "LastChildFill") { return true; }
        } else if (safeTag == "UniformGrid") {
            if (pn == "Rows" || pn == "Columns" || pn == "FirstColumn" || pn == "Spacing") { return true; }
        } else if (safeTag == "ScrollViewer") {
            if (pn == "VerticalScrollBarVisibility" || pn == "HorizontalScrollBarVisibility" || pn == "CanContentScroll") { return true; }
        } else if (safeTag == "Viewbox") {
            if (pn == "Stretch" || pn == "StretchDirection") { return true; }
        } else if (safeTag == "TextBlock") {
            if (pn == "Text" || pn == "FontFamily" || pn == "FontSize" || pn == "FontWeight" || pn == "FontStyle" ||
                pn == "TextAlignment" || pn == "TextWrapping" || pn == "TextTrimming" ||
                pn == "LineHeight" || pn == "CharacterSpacing" || pn == "MaxLines") { return true; }
        } else if (safeTag == "TextBox" || safeTag == "PasswordBox") {
            if (pn == "PlaceholderText" || pn == "MaxLength" || pn == "FontFamily" || pn == "FontSize" || pn == "FontWeight") { return true; }
            if (safeTag == "TextBox" && (pn == "Text" || pn == "IsReadOnly" || pn == "AcceptsReturn" || pn == "TextAlignment" || pn == "TextWrapping")) { return true; }
            if (safeTag == "PasswordBox" && pn == "PasswordChar") { return true; }
        } else if (safeTag == "Button" || safeTag == "RepeatButton" || safeTag == "ToggleButton" ||
                   safeTag == "CheckBox" || safeTag == "RadioButton" || safeTag == "Label" ||
                   safeTag == "GroupBox" || safeTag == "Expander" || safeTag == "TabItem") {
            if (pn == "Content" || pn == "Header" || pn == "FontFamily" || pn == "FontSize" || pn == "FontWeight" ||
                pn == "HorizontalContentAlignment" || pn == "VerticalContentAlignment") { return true; }
            if (this.SupportsCommandXamlTag(safeTag) && (pn == "Command" || pn == "CommandParameter")) { return true; }
            if ((safeTag == "ToggleButton" || safeTag == "CheckBox" || safeTag == "RadioButton") && pn == "IsChecked") { return true; }
            if (safeTag == "RadioButton" && pn == "GroupName") { return true; }
            if (safeTag == "Expander" && (pn == "IsExpanded" || pn == "ExpandDirection")) { return true; }
        } else if (safeTag == "Image" || safeTag == "RenderTargetView") {
            if (pn == "Source" || pn == "Stretch" || pn == "StretchDirection") { return true; }
        } else if (safeTag == "Slider" || safeTag == "ProgressBar" || safeTag == "ScrollBar") {
            if (pn == "Value" || pn == "Minimum" || pn == "Maximum" || pn == "Orientation" ||
                pn == "SmallChange" || pn == "LargeChange") { return true; }
            if (safeTag == "ProgressBar" && pn == "IsIndeterminate") { return true; }
            if (safeTag == "Slider" && (pn == "TickFrequency" || pn == "IsSnapToTickEnabled")) { return true; }
        } else if (safeTag == "ItemsControl" || safeTag == "ListBox" || safeTag == "ListView" ||
                   safeTag == "ComboBox" || safeTag == "TabControl") {
            if (pn == "ItemsSource" || pn == "DisplayMemberPath" || pn == "FontSize" || pn == "FontWeight") { return true; }
            if (safeTag != "ItemsControl" && (pn == "SelectedIndex" || pn == "SelectedItem" || pn == "SelectedValuePath")) { return true; }
            if ((safeTag == "ListBox" || safeTag == "ListView") && pn == "SelectionMode") { return true; }
            if (safeTag == "ComboBox" && (pn == "IsEditable" || pn == "Text" || pn == "PlaceholderText")) { return true; }
            if (safeTag == "TabControl" && pn == "TabStripPlacement") { return true; }
        } else if (this.IsShapeXamlTag(safeTag)) {
            if (pn == "StrokeThickness" || pn == "Stretch" || pn == "StrokeDashArray" || pn == "StrokeStartLineCap") { return true; }
            if (safeTag == "Path" && (pn == "Data" || pn == "TrimStart" || pn == "TrimEnd")) { return true; }
            if (safeTag == "Rectangle" && (pn == "RadiusX" || pn == "RadiusY")) { return true; }
            if (safeTag == "Line" && (pn == "X1" || pn == "Y1" || pn == "X2" || pn == "Y2")) { return true; }
            if ((safeTag == "Polygon" || safeTag == "Polyline") && pn == "Points") { return true; }
        } else if (safeTag == "BoxShadow") {
            if (pn == "Color" || pn == "BlurRadius" || pn == "OffsetX" || pn == "OffsetY" ||
                pn == "Spread" || pn == "ShadowOpacity" || pn == "Inside") { return true; }
        } else if (safeTag == "MotionView") {
            if (pn == "Source" || pn == "StateMachine" || pn == "Artboard" || pn == "Speed" || pn == "IsPaused" || pn == "Stretch") { return true; }
        }
        return false;
    }

    public bool IsCoreCuratedXamlProp(string pn) {
        return this.IsCuratedForTag(this._xamlLastInspectedTag, this._xamlInspParentTag, pn);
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
            return this.MakeCompactBoolRow(elemId, pName, pName, curVal, srcKind, mixed);
        }
        if (pKind == "Brush" || pKind == "Color" || this.IsBrushOrColorXamlProp(pName)) {
            return this.MakeBrushSchemaRow(elemId, pName, curVal, srcKind);
        }
        if (pKind == "Point") {
            bool isNorm = (pName == "RenderTransformOrigin" || pName == "StartPoint" || pName == "EndPoint" ||
                           pName == "Center" || pName == "GradientOrigin");
            return this.MakePointPropRow(elemId, pName, pName, curVal, srcKind,
                isNorm ? 0.5f : 0.0f, isNorm ? 0.5f : 0.0f,
                isNorm ? 0.0f : -10000.0f, isNorm ? 1.0f : 10000.0f, isNorm ? 0.05f : 1.0f);
        }
        if (pKind == "Thickness" || pKind == "CornerRadius") {
            return this.MakeThicknessSchemaRow(elemId, pName, curVal, srcKind);
        }
        if (pKind == "Float" || pKind == "Double" || pKind == "Length" || pKind == "Number") {
            float minLim = (pName == "MinWidth" || pName == "MaxWidth" || pName == "MinHeight" || pName == "MaxHeight" ||
                            pName == "Width" || pName == "Height" || pName == "FontSize" || pName == "StrokeThickness" ||
                            pName == "LineHeight" || pName == "Spacing") ? 0.0f : -10000.0f;
            float maxLim = (pName == "Opacity" || pName == "SelectionOpacity") ? 1.0f : 16384.0f;
            float stepLim = (pName == "Opacity" || pName == "SelectionOpacity") ? 0.02f : 1.0f;
            int decs = (pName == "Opacity" || pName == "SelectionOpacity") ? 2 : 1;
            return this.MakeXamlScrubberRow(elemId, pName, pName, "#", 0.0f, minLim, maxLim, stepLim, decs, true);
        }
        if (pKind == "Int" || pKind == "Integer" || pKind == "int") {
            return this.MakeXamlScrubberRow(elemId, pName, pName, "#", 0.0f, -10000.0f, 10000.0f, 1.0f, 0, true);
        }
        return this.MakeBlendPropRow(elemId, pName, curVal, srcKind);
    }

    // ========================================================================
    // Main Inspector Rebuild Entrypoint (builds detached, mounts ONCE)
    // ========================================================================
    public void RebuildBlendXamlInspector(string tagName, int elemId, int line1) {
        this.ClearXamlBrushDropSlots(elemId);
        if (this._xamlPropsPanel == null) { return; }
        this._btnXamlSolidEye = null;
        this._btnXamlGradEye = null;
        // Preserve cached Solid ColorPicker before disposing old panel subtree
        if (this._cachedSolidColorPicker != null && this._cachedSolidColorPicker.Parent != null) {
            UIElement oldCpParent = this._cachedSolidColorPicker.Parent;
            if (oldCpParent is Border) {
                (oldCpParent as Border).Child = null;
            } else {
                oldCpParent.RemoveChild(this._cachedSolidColorPicker);
            }
        }
        StackPanel oldPanel = this._xamlPropsPanel;
        if (this._xamlCtxPanel != null) {
            this._xamlCtxPanel.RemoveChild(oldPanel);
            var nextPanel = new StackPanel();
            nextPanel.Orientation = Orientation.Vertical;
            nextPanel.Spacing = 5.0f;
            this._xamlPropsPanel = nextPanel;
            this.PopulateBlendXamlInspector(tagName, elemId, line1);
            this._xamlCtxPanel.AddChild(this._xamlPropsPanel);
            if (oldPanel != null) { oldPanel.DisposeSubtree(); }
        } else {
            this.ClearPanelChildrenSafely(this._xamlPropsPanel);
            this.PopulateBlendXamlInspector(tagName, elemId, line1);
        }
    }

    public void PopulateBlendXamlInspector(string tagName, int elemId, int line1) {
        this.ClearAnimInspectorBindings();
        this._xamlTriggersBody = null;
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
            if (this.IsShapeXamlTag(safeTag)) {
                this._xamlInspBrushTarget = "Fill";
            } else if (safeTag == "TextBlock") {
                string bgCheck = this.FindStagedXamlPropVal("Background", "");
                this._xamlInspBrushTarget = bgCheck.Length == 0 ? "Foreground" : "Background";
            } else {
                if (this._xamlInspBrushTarget == "Fill" || this._xamlInspBrushTarget == "Stroke" ||
                    (this._xamlInspBrushTarget == "Foreground" && this.IsContainerOnlyXamlTag(safeTag))) {
                    this._xamlInspBrushTarget = "Background";
                } else if (this._xamlInspBrushTarget == "Foreground") {
                    string bgHas = this.FindStagedXamlPropVal("Background", "");
                    if (bgHas.Length > 0) {
                        this._xamlInspBrushTarget = "Background";
                    }
                }
            }
            string initBv = this.FindStagedXamlPropVal(this._xamlInspBrushTarget, "");
            this._xamlInspBrushMode = initBv.StartsWith("{") ? "Resource" : "Solid";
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
        if (safeTag == "Grid" || safeTag == "UniformGrid") { tagIcon = "layout_grid"; }
        else if (safeTag == "StackPanel") { tagIcon = "widget_stack"; }
        else if (safeTag == "WrapPanel") { tagIcon = "layout_wrap"; }
        else if (safeTag == "DockPanel") { tagIcon = "layout_dock"; }
        else if (safeTag == "Canvas") { tagIcon = "layout_canvas"; }
        else if (safeTag == "ScrollViewer" || safeTag == "ScrollBar") { tagIcon = "layout_scroll"; }
        else if (safeTag == "Button" || safeTag == "RepeatButton" || safeTag == "ToggleButton") { tagIcon = "widget_btn"; }
        else if (safeTag == "TextBlock" || safeTag == "Label") { tagIcon = "widget_text"; }
        else if (safeTag == "TextBox" || safeTag == "PasswordBox") { tagIcon = "widget_textbox"; }
        else if (safeTag == "Slider") { tagIcon = "widget_slider"; }
        else if (safeTag == "ProgressBar") { tagIcon = "sliders"; }
        else if (safeTag == "CheckBox" || safeTag == "RadioButton") { tagIcon = "widget_check"; }
        else if (safeTag == "ComboBox" || safeTag == "ListBox" || safeTag == "ListView") { tagIcon = "list_columns"; }
        else if (safeTag == "Path" || safeTag == "Line" || safeTag == "Polygon" || safeTag == "Polyline") { tagIcon = "pen_path"; }
        else if (safeTag == "Border") { tagIcon = "shape_border"; }
        else if (safeTag == "Rectangle") { tagIcon = "shape_rect"; }
        else if (safeTag == "Ellipse") { tagIcon = "shape_ellipse"; }
        else if (safeTag == "Image" || safeTag == "RenderTargetView") { tagIcon = "media_img"; }
        else if (safeTag == "MotionView") { tagIcon = "motion_amob"; }
        tagRow.AddChild(this.MakeVectorIcon(tagIcon, 13.0f, "Theme.AccentHover"));

        int multiCount = (this._xamlMultiSelIds != null && this._xamlMultiSelIds.Length > 1) ? this._xamlMultiSelIds.Length : 1;
        string headerBadgeTxt = multiCount > 1
            ? ("<" + safeTag + "> (+" + EditorMath.IntToStr(multiCount - 1) + ")")
            : ("<" + safeTag + ">");
        var tagBadge = new TextBlock(headerBadgeTxt);
        tagBadge.FontSize = 12.0f;
        tagBadge.FontWeight = "Bold";
        tagBadge.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        this.BindThemeForeground(tagBadge, "Theme.TextPrimary");
        tagBadge.VerticalAlignment = VerticalAlignment.Center;
        tagRow.AddChild(tagBadge);

        var btnGotoLine = this.MakeInspectorActionButton("goto_code", "Ln " + EditorMath.IntToStr(line1), "Jump to XAML Source Line " + EditorMath.IntToStr(line1), "Theme.BgInput", "Theme.AccentHover", "");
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

        var btnDup = this.MakeIconButton("duplicate", "Duplicate Element (Ctrl+D)", "Theme.Transparent", "Theme.TextSecondary", "xaml_duplicate_selected");
        btnDup.Width = 22.0f; btnDup.Height = 22.0f;
        this.MarkButtonLocalChrome(btnDup);

        var btnWrapG = this.MakeIconButton("layout_grid", "Wrap in <Grid> (Ctrl+G)", "Theme.Transparent", "Theme.TextSecondary", "");
        btnWrapG.Width = 22.0f; btnWrapG.Height = 22.0f;
        this.MarkButtonLocalChrome(btnWrapG);
        btnWrapG.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_wrap_selected", self.EncodePayloadPair("textPayload", "Grid"));
        };

        var btnUnwrap = this.MakeIconButton("unwrap", "Unwrap Container (Ctrl+Shift+G)", "Theme.Transparent", "Theme.TextSecondary", "xaml_unwrap_selected");
        btnUnwrap.Width = 22.0f; btnUnwrap.Height = 22.0f;
        this.MarkButtonLocalChrome(btnUnwrap);

        var btnIdMore = this.MakeIconButton("template",
            this.LocText("TipIdStyleTemplateMenu", "Style, ControlTemplate & UserControl Actions..."),
            "Theme.Transparent", "Theme.Purple", "");
        btnIdMore.Width = 22.0f; btnIdMore.Height = 22.0f;
        this.MarkButtonLocalChrome(btnIdMore);
        btnIdMore.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlIdMoreMenu != null && self._xamlIdMoreMenu.IsOpen &&
                self.IsSameElement(self._xamlIdMoreMenu.PlacementTarget, btnIdMore)) {
                self._xamlIdMoreMenu.IsOpen = false;
                return;
            }
            if (self._xamlIdMoreMenu != null) {
                self._xamlIdMoreMenu.IsOpen = false;
                self._xamlIdMoreMenu.DisposeSubtree();
                self._xamlIdMoreMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);

            MenuItem miExtStyle = self.MakeStudioMenuItem("style_extract", "Extract Element to Style...", "", false, false, "Theme.AccentHover");
            miExtStyle.Click += (object s2, RoutedEventArgs e2) => {
                string baseNm = self.GetSelectedXamlElementName();
                if (baseNm.Length == 0) { baseNm = safeTag; }
                string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                             self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                             self.EncodePayloadPair("textPayload", baseNm + "Style");
                self.DispatchCommand("xaml_extract_style", enc);
            };
            cm.AddItem(miExtStyle);

            var originalTemplate = self.MakeStudioMenuItem("template", "Edit Original Template…", "", false, false, "Theme.AccentHover");
            originalTemplate.Click += (object s2, RoutedEventArgs e2) => {
                bool item = safeTag == "ItemsControl" || safeTag == "ListBox" || safeTag == "ListView" || safeTag == "ComboBox" || safeTag == "TabControl";
                self.DispatchCommand("xaml_open_template_original", self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                    self.EncodePayloadPair("extra.itemTemplate", item ? "1" : "0") + self.EncodePayloadPair("extra.autoTemplate", "1"));
            };
            cm.AddItem(originalTemplate);
            MenuItem miTplCopy = self.MakeStudioMenuItem("template", "Edit a Template Copy…", "", false, false, "Theme.Purple");
            miTplCopy.Click += (object s2, RoutedEventArgs e2) => {
                if (safeTag == "ItemsControl" || safeTag == "ListBox" || safeTag == "ListView" || safeTag == "ComboBox") {
                    string dtEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                   self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                    self.DispatchCommand("xaml_edit_data_template_copy", dtEnc);
                } else {
                    string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                                 self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                                 self.EncodePayloadPair("textPayload", safeTag + "TemplateStyle");
                    self.DispatchCommand("xaml_edit_template_copy", enc);
                }
            };
            cm.AddItem(miTplCopy);

            MenuItem miTplNew = self.MakeStudioMenuItem("template", "Create New ControlTemplate / ItemTemplate...", "", false, false, "Theme.TextSecondary");
            miTplNew.Click += (object s2, RoutedEventArgs e2) => {
                string enc = self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                             self.EncodePayloadPair("extra.createNew", "1");
                if (safeTag == "ItemsControl" || safeTag == "ListBox" || safeTag == "ListView" || safeTag == "ComboBox") {
                    self.DispatchCommand("xaml_edit_data_template_copy", enc);
                } else {
                    self.DispatchCommand("xaml_edit_template_copy", enc);
                }
            };
            cm.AddItem(miTplNew);

            MenuItem miMakeUc = self.MakeStudioMenuItem("prefab", "Make Into Reusable UserControl...", "", false, false, "Theme.Info");
            miMakeUc.Click += (object s2, RoutedEventArgs e2) => {
                string ucNm = self.GetSelectedXamlElementName();
                if (ucNm.Length == 0) { ucNm = safeTag + "Card"; }
                string ucEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                               self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                               self.EncodePayloadPair("extra.uniqueName", "1") +
                               self.EncodePayloadPair("textPayload", ucNm);
                self.DispatchCommand("xaml_make_user_control", ucEnc);
            };
            cm.AddItem(miMakeUc);

            self._xamlIdMoreMenu = cm;
            cm.PlacementTarget = btnIdMore;
            cm.IsOpen = true;
        };

        var btnDel = this.MakeIconButton("trash", "Delete Selected Element (Del)", "Theme.Transparent", "Theme.Danger", "xaml_delete_selected");
        btnDel.Width = 22.0f; btnDel.Height = 22.0f;
        this.MarkButtonLocalChrome(btnDel);

        quickActRow.AddChild(btnDup);
        quickActRow.AddChild(btnWrapG);
        quickActRow.AddChild(btnUnwrap);
        quickActRow.AddChild(btnIdMore);
        quickActRow.AddChild(btnDel);

        idTopRow.AddChild(tagRow);
        idTopRow.AddChild(quickActRow);
        idStack.AddChild(idTopRow);

        idStack.AddChild(this.MakeBlendPropRow(elemId, "x:Name", this.FindStagedXamlPropVal("x:Name", ""), this.FindStagedXamlPropSource("x:Name")));

        string[] visVals = new string[3];
        visVals[0] = "Visible"; visVals[1] = "Hidden"; visVals[2] = "Collapsed";
        string[] visLbls = new string[3];
        visLbls[0] = "Vis"; visLbls[1] = "Hid"; visLbls[2] = "Col";
        idStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Visibility", "Visibility", visVals, visLbls, "Visible"));
        idStack.AddChild(this.MakeDualBoolToggleRow(elemId, "Enabled", "IsEnabled", true, "HitTest", "IsHitTestVisible", true));

        if (safeTag == "MotionView") {
            var mvQuickRow = new StackPanel();
            mvQuickRow.Orientation = Orientation.Horizontal;
            mvQuickRow.Spacing = 6.0f;
            string editAmobLbl = this.LocText("BtnEditAmob", "Edit .amob").Replace(" ↗", "").Replace("↗", "");
            var btnEditAmob = this.MakeTinyButton(editAmobLbl, "Drill Down In-Place to .amob Motion Stage", "Theme.Accent", "Theme.TextOnAccent", "");
            btnEditAmob.Height = 24.0f;
            this.SetDualIconButtonContent(
                btnEditAmob,
                "external_edit",
                "",
                editAmobLbl,
                "Theme.TextOnAccent",
                "Theme.TextOnAccent",
                12.0f);
            btnEditAmob.Click += (object s, RoutedEventArgs e) => {
                string dEnc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                              self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId));
                self.DispatchCommand("drill_down", dEnc);
            };
            var btnMvEvents = this.MakeInspectorActionButton("bolt", this.LocText("BtnEvents", "Events"), "Inspect MotionView Events (MotionEvent / Loaded)", "Theme.Purple", "Theme.TextOnAccent", "");
            btnMvEvents.Height = 24.0f;
            btnMvEvents.Click += (object s, RoutedEventArgs e) => {
                self._xamlInspTopMode = "Events";
                self.RebuildBlendXamlInspector(safeTag, capId, line1);
            };
            mvQuickRow.AddChild(btnEditAmob);
            mvQuickRow.AddChild(btnMvEvents);
            idStack.AddChild(mvQuickRow);
        }

        idCard.Child = idStack;
        this._xamlPropsPanel.AddChild(idCard);

        // ====================================================================
        // Interactions ⚡ Mode Branch (Triggers + Behaviors + Routed Events)
        // Note: Design Data now lives cleanly in Left-Bottom [Assets | Resources | Data]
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
                    if (sn == "NineSlice" && (safeTag == "Image" || safeTag == "Border")) { continue; }
                    string sk = this._xamlSchemaPropKinds[si];
                    string sv = this._xamlSchemaCurVals[si];
                    if (sk == "Object" && (sv == null || sv.Length == 0)) { continue; }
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
                    if (pName == "NineSlice" && (safeTag == "Image" || safeTag == "Border")) { continue; }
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
                noMatch.FontSize = 11.5f;
                this.BindThemeForeground(noMatch, "Theme.TextMuted");
                fStack.AddChild(noMatch);
            }
            fCard.Child = fStack;
            this._xamlPropsPanel.AddChild(fCard);
            return;
        }

        // ====================================================================
        // Designer-Priority Card Ordering:
        // 1. Control / Container Primary Semantics (Text, Content, Grid Tracks, Range, Items, Media, Shape)
        // 2. Layout & Constraints (Parent Slot, Alignment, Dimensions, Margin/Padding, ZIndex)
        // 3. Brushes & Appearance (Fill/Stroke/Bg/Border/Text, BorderThickness, CornerRadius, Opacity, BlendMode)
        // 4. Schema-Driven Additional Properties + Transform, Effects & Style
        // ====================================================================
        this.AppendXamlElementPrimaryCard(safeTag, elemId, line1);
        this.AppendXamlLayoutInspectorCard(safeTag, elemId, line1);
        this.AppendXamlBrushesInspectorCard(safeTag, elemId, line1);
        this.AppendXamlSchemaAndTransformCards(safeTag, elemId, line1);

        // Apply initial 3-state animation visuals / live playhead values (State A / B / C)
        this.SyncXamlInspectorPlayheadValues();
    }

    public void AppendXamlBrushesInspectorCard(string safeTag, int elemId, int line1) {
        var self = this;
        int capId = elemId;
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle(this.LocText("XamlCatBrushes", "Brushes & Appearance")));
        var brushCard = this.MakeCtxCardBorder();
        var brushStack = new StackPanel();
        brushStack.Orientation = Orientation.Vertical;
        brushStack.Spacing = 5.0f;

        bool isBrushlessTag = (safeTag == "Image" || safeTag == "RenderTargetView" || safeTag == "Viewbox");
        bool hasExplicitSurfaceBrush =
            this.FindStagedXamlPropSource("Background") != 0 ||
            this.FindStagedXamlPropSource("BorderBrush") != 0 ||
            this.FindStagedXamlPropSource("Foreground") != 0;
        if (isBrushlessTag && !hasExplicitSurfaceBrush) {
            brushStack.AddChild(this.MakeXamlScrubberRow(elemId, "Opacity", "Opacity", "α", 1.0f, 0.0f, 1.0f, 0.02f, 2, true));
            brushStack.AddChild(this.MakeDropdownEnumRow(elemId, "BlendMode", "Normal,Multiply,Screen,Additive",
                this.FindStagedXamlPropVal("BlendMode", "Normal"),
                this.FindStagedXamlPropSource("BlendMode"),
                this.IsXamlPropMixed("BlendMode")));
            brushStack.AddChild(this.MakeXamlScrubberRow(elemId, "Glow", "Glow", "G", 0.0f, 0.0f, 32.0f, 0.5f, 1, true));
            brushCard.Child = brushStack;
            this._xamlPropsPanel.AddChild(brushCard);
            return;
        }

        string activeBrushProp = this._xamlInspBrushTarget;
        this._xamlInspectorGradientApply = null;
        this.LoadXamlInspectorGradientSlot(activeBrushProp);
        string curBrushVal = this.FindStagedXamlPropVal(activeBrushProp, "");
        int curBrushSrc = this.FindStagedXamlPropSource(activeBrushProp);

        // Blend 3-Slot Side-by-Side Brush Strip + Mode Dropdown (1-Click Target Switch + Live Swatches!)
        var bTargets = new string[0];
        var bShortLbls = new string[0];
        if (this.IsShapeXamlTag(safeTag)) {
            bTargets.Push("Fill"); bShortLbls.Push("Fill");
            bTargets.Push("Stroke"); bShortLbls.Push("Stroke");
        } else if (this.IsContainerOnlyXamlTag(safeTag)) {
            bTargets.Push("Background"); bShortLbls.Push("Bg");
            bTargets.Push("BorderBrush"); bShortLbls.Push("Border");
        } else {
            bTargets.Push("Background"); bShortLbls.Push("Bg");
            bTargets.Push("BorderBrush"); bShortLbls.Push("Border");
            bTargets.Push("Foreground"); bShortLbls.Push("Text");
        }

        var brushTopRow = new Grid();
        brushTopRow.SetColumnDefinitions("*,84");
        brushTopRow.ColumnSpacing = 4.0f;

        var slotCapsule = new Border();
        slotCapsule.CornerRadius = new CornerRadius(4.5f);
        slotCapsule.Padding = new Thickness(2.0f);
        slotCapsule.BorderThickness = new Thickness(0.0f);
        this.BindThemeBackground(slotCapsule, "Theme.BgDeep");
        this.BindThemeBorder(slotCapsule, "Theme.Transparent");

        var slotGrid = new Grid();
        slotGrid.SetColumnDefinitions(bTargets.Length == 2 ? "*,*" : "*,*,*");
        slotGrid.ColumnSpacing = 2.0f;
        for (int bsi = 0; bsi < bTargets.Length; bsi += 1) {
            string slotProp = bTargets[bsi];
            string slotVal = this.FindStagedXamlPropVal(slotProp, "");
            bool isSlotActive = (slotProp == activeBrushProp);
            var slotBtn = new Button();
            slotBtn.Height = 22.0f;
            slotBtn.Padding = new Thickness(5.0f, 1.0f, 5.0f, 1.0f);
            slotBtn.CornerRadius = new CornerRadius(3.5f);
            slotBtn.BorderThickness = new Thickness(0.0f);
            slotBtn.Focusable = false;
            this.BindThemeBackground(slotBtn, isSlotActive ? "Theme.BgToggleActive" : "Theme.Transparent");
            this.BindThemeBorder(slotBtn, "Theme.Transparent");
            slotBtn.SetToolTip("Edit " + slotProp + (slotVal.Length > 0 ? (" (" + slotVal + ")") : " (Unset)"));

            string slotIconName = "brush_bg";
            if (slotProp == "BorderBrush" || slotProp == "Stroke") {
                slotIconName = "brush_border";
            } else if (slotProp == "Foreground") {
                slotIconName = "brush_text";
            }

            var sRow = new StackPanel();
            sRow.Orientation = Orientation.Horizontal;
            sRow.Spacing = 4.0f;
            sRow.VerticalAlignment = VerticalAlignment.Center;
            sRow.IsHitTestVisible = false;
            Path sIcon = this.MakeVectorIcon(
                slotIconName,
                11.5f,
                isSlotActive ? "Theme.AccentHover" : "Theme.TextMuted");
            var sTxt = new TextBlock(bShortLbls[bsi]);
            sTxt.FontSize = 11.0f;
            sTxt.FontWeight = isSlotActive ? "SemiBold" : "Normal";
            this.BindThemeForeground(sTxt, isSlotActive ? "Theme.TextPrimary" : "Theme.TextSecondary");
            sRow.AddChild(sIcon);
            sRow.AddChild(sTxt);
            slotBtn.SetContent(sRow);
            this.MarkButtonLocalChrome(slotBtn);
            string capSlot = slotProp;
            slotBtn.Click += (object s, RoutedEventArgs e) => {
                self._xamlInspBrushTarget = capSlot;
                string nextBv = self.FindStagedXamlPropVal(capSlot, "");
                self._xamlInspBrushMode = nextBv.StartsWith("{") ? "Resource" : "Solid";
                self.RebuildBlendXamlInspector(safeTag, capId, line1);
            };
            UIElement.SetGridColumn(slotBtn, bsi);
            slotGrid.AddChild(slotBtn);
            this.RegisterXamlBrushDropSlot(slotBtn, slotProp, capId);
        }
        slotCapsule.Child = slotGrid;
        UIElement.SetGridColumn(slotCapsule, 0);

        var btnBrushMode = this.MakeTinyButton("", "Select Brush Fill Mode", "Theme.BgInput", "Theme.TextPrimary", "");
        btnBrushMode.Height = 24.0f;
        btnBrushMode.HorizontalContentAlignment = HorizontalAlignment.Stretch;
        btnBrushMode.Padding = new Thickness(6.0f, 1.0f, 5.0f, 1.0f);
        var bmGrid = new Grid();
        bmGrid.SetColumnDefinitions("*,12");
        bmGrid.IsHitTestVisible = false;
        var bmTxt = new TextBlock(this._xamlInspBrushMode);
        bmTxt.FontSize = 11.5f;
        bmTxt.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(bmTxt, "Theme.TextPrimary");
        UIElement.SetGridColumn(bmTxt, 0);
        Path bmChev = this.MakeVectorIcon("chevron_down", 8.5f, "Theme.TextMuted");
        UIElement.SetGridColumn(bmChev, 1);
        bmGrid.AddChild(bmTxt);
        bmGrid.AddChild(bmChev);
        btnBrushMode.SetContent(bmGrid);
        this.MarkButtonLocalChrome(btnBrushMode);
        UIElement.SetGridColumn(btnBrushMode, 1);
        btnBrushMode.IsEnabled = this._xamlInspectorGradientState != "edit" && this._xamlInspectorGradientState != "readonly";
        btnBrushMode.Click += (object s, RoutedEventArgs e) => {
            if (self._xamlBrushModeMenu != null && self._xamlBrushModeMenu.IsOpen &&
                self.IsSameElement(self._xamlBrushModeMenu.PlacementTarget, btnBrushMode)) {
                self._xamlBrushModeMenu.IsOpen = false;
                return;
            }
            if (self._xamlBrushModeMenu != null) {
                self._xamlBrushModeMenu.IsOpen = false;
                self._xamlBrushModeMenu.DisposeSubtree();
                self._xamlBrushModeMenu = null;
            }
            var cm = new ContextMenu();
            self.PrepareCleanContextMenu(cm);
            string[] bModes = new string[0];
            bModes.Push("None"); bModes.Push("Solid");
            if (self._xamlInspectorGradientState == "create") { bModes.Push("Linear"); }
            bModes.Push("Resource");
            for (int bmi = 0; bmi < bModes.Length; bmi += 1) {
                string capBm = bModes[bmi];
                var mi = new MenuItem(capBm);
                mi.Click += (object s2, RoutedEventArgs e2) => {
                    self._xamlInspBrushMode = capBm;
                    if (capBm == "None") {
                        self.RemoveXamlAttrEdit(capId, activeBrushProp);
                    } else {
                        self.RebuildBlendXamlInspector(safeTag, capId, line1);
                    }
                };
                cm.AddItem(mi);
            }
            self._xamlBrushModeMenu = cm;
            cm.PlacementTarget = btnBrushMode;
            cm.IsOpen = true;
        };

        brushTopRow.AddChild(slotCapsule);
        brushTopRow.AddChild(btnBrushMode);
        brushStack.AddChild(brushTopRow);

        if (this._xamlInspBrushMode == "Read-only") {
            var readOnlyBrush = new TextBlock(this.LocText("TipXamlInspectorGradientReadOnly",
                "Read-only here. Edit the original brush or binding in XAML source."));
            readOnlyBrush.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(readOnlyBrush, "Theme.TextMuted");
            brushStack.AddChild(readOnlyBrush);
        } else if (this._xamlInspBrushMode == "None") {
            var noneRow = new Grid();
            noneRow.SetColumnDefinitions("*,Auto");
            noneRow.ColumnSpacing = 4.0f;
            var noneTb = new TextBlock(activeBrushProp + " unset / transparent");
            noneTb.FontSize = 11.5f;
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
        } else if (this._xamlInspBrushMode == "Linear") {
            this.EnsureDefaultGradientStops();
            bool isExistingGradient = this._xamlInspectorGradientState == "edit";
            string capturedGradientToken = this._xamlInspectorGradientToken;
            string capturedGradientState = this._xamlInspectorGradientState;
            this._xamlGradPreviewBar = null;

            this._xamlGradPreviewBar = new CustomDrawElement((DrawingContext dc) => {
                self.RenderXamlGradientPreviewBar(dc);
            });
            this._xamlGradPreviewBar.Height = 34.0f;
            this._xamlGradPreviewBar.ClipToBounds = true;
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

            var btnAddStop = this.MakeIconButton("add", "Insert Midpoint GradientStop", "Theme.BgInput", "Theme.AccentHover", "");
            btnAddStop.Width = 23.0f;
            btnAddStop.Height = 23.0f;
            this.MarkButtonLocalChrome(btnAddStop);
            btnAddStop.IsEnabled = !isExistingGradient;
            if (isExistingGradient) { btnAddStop.SetToolTip(this.LocText("TipXamlGradUseCanvasStops", "Use the canvas Gradient Stops tool to change the stop count.")); }
            btnAddStop.Click += (object s, RoutedEventArgs e) => {
                self._xamlGradStopOffsets.Push(0.50f);
                self._xamlGradStopColors.Push(self.SampleGradientStopsAt(0.50f));
                self._xamlGradSelectedStop = self._xamlGradStopOffsets.Length - 1;
                self.SyncSelectedGradientStopControls();
                if (self._xamlGradPreviewBar != null) { self._xamlGradPreviewBar.InvalidateDraw(); }
            };
            UIElement.SetGridColumn(btnAddStop, 1);

            var btnDelStop = this.MakeIconButton("trash", "Delete Selected GradientStop (Min 2 Stops)", "Theme.BgInput", "Theme.Danger", "");
            btnDelStop.Width = 23.0f;
            btnDelStop.Height = 23.0f;
            this.MarkButtonLocalChrome(btnDelStop);
            btnDelStop.IsEnabled = !isExistingGradient;
            if (isExistingGradient) { btnDelStop.SetToolTip(this.LocText("TipXamlGradUseCanvasStops", "Use the canvas Gradient Stops tool to change the stop count.")); }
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

            // Selected Stop ColorPicker + Eyedropper
            var gradPickerRow = new Grid();
            gradPickerRow.SetColumnDefinitions("*,24");
            gradPickerRow.ColumnSpacing = 4.0f;
            this._xamlGradStopColorPicker = new ColorPicker();
            this._xamlGradStopColorPicker.ShowInlineSpectrum = false;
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
            UIElement.SetGridColumn(this._xamlGradStopColorPicker, 0);
            var btnGradEye = this.MakeIconButton("eyedropper", "Sample Color from Screen/Window", "Theme.BgInput", "Theme.TextSecondary", "");
            btnGradEye.Width = 24.0f;
            btnGradEye.Height = 24.0f;
            btnGradEye.VerticalAlignment = VerticalAlignment.Center;
            this.MarkButtonLocalChrome(btnGradEye);
            btnGradEye.Click += (object s, RoutedEventArgs e) => {
                self.StartXamlColorEyedropper("grad_stop");
            };
            this._btnXamlGradEye = btnGradEye;
            this.SyncXamlEyedropperButtons();
            UIElement.SetGridColumn(btnGradEye, 1);
            gradPickerRow.AddChild(this._xamlGradStopColorPicker);
            gradPickerRow.AddChild(btnGradEye);
            brushStack.AddChild(gradPickerRow);

            // Compact Angle Dropdown + Apply Gradient Button
            var angleRow = new Grid();
            angleRow.SetColumnDefinitions("Auto,*");
            angleRow.ColumnSpacing = 4.0f;

            string angLbl = EditorMath.IntToStr(EditorMath.RoundToInt(this._xamlGradAngleDeg)) + "°";
            var btnAngleDrop = this.MakeDropdownButton(angLbl, "LinearGradient Angle", "Theme.BgInput", "Theme.TextSecondary");
            btnAngleDrop.Height = 24.0f;
            btnAngleDrop.FontSize = 11.5f;
            this.SetDropdownButtonLabel(btnAngleDrop, angLbl, "Theme.TextSecondary");
            this.MarkButtonLocalChrome(btnAngleDrop);
            btnAngleDrop.IsEnabled = !isExistingGradient || this._xamlInspectorGradientCanRotate;
            if (!btnAngleDrop.IsEnabled) { btnAngleDrop.SetToolTip(this.LocText("TipXamlGradNeedAxis", "Define literal StartPoint and EndPoint in XAML to rotate this gradient.")); }
            UIElement.SetGridColumn(btnAngleDrop, 0);
            btnAngleDrop.Click += (object s, RoutedEventArgs e) => {
                if (self._xamlGradAngleMenu != null && self._xamlGradAngleMenu.IsOpen &&
                    self.IsSameElement(self._xamlGradAngleMenu.PlacementTarget, btnAngleDrop)) {
                    self._xamlGradAngleMenu.IsOpen = false;
                    return;
                }
                if (self._xamlGradAngleMenu != null) {
                    self._xamlGradAngleMenu.IsOpen = false;
                    self._xamlGradAngleMenu.DisposeSubtree();
                    self._xamlGradAngleMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                float[] angles = new float[5];
                angles[0] = 0.0f; angles[1] = 45.0f; angles[2] = 90.0f; angles[3] = 135.0f; angles[4] = 180.0f;
                for (int ai = 0; ai < 5; ai += 1) {
                    float capAng = angles[ai];
                    var mi = new MenuItem(EditorMath.IntToStr(EditorMath.RoundToInt(capAng)) + "°");
                    mi.Click += (object s2, RoutedEventArgs e2) => {
                        if (self._xamlInspectorGradientToken != capturedGradientToken ||
                            self._xamlInspBrushTarget != activeBrushProp) { return; }
                        self._xamlGradAngleDeg = capAng;
                        self.RebuildBlendXamlInspector(safeTag, capId, line1);
                    };
                    cm.AddItem(mi);
                }
                self._xamlGradAngleMenu = cm;
                cm.PlacementTarget = btnAngleDrop;
                cm.IsOpen = true;
            };
            angleRow.AddChild(btnAngleDrop);

            string actionLabel = isExistingGradient ? this.LocText("XamlInspectorApplyGradient", "Apply Gradient")
                : this.LocText("XamlInspectorCreateGradient", "Create Gradient");
            var btnApplyGrad = this.MakeInspectorActionButton("apply", actionLabel,
                actionLabel + " on " + activeBrushProp + (isExistingGradient ? " without replacing its XAML" : " (replaces a local solid value, if set)"),
                "Theme.Accent", "Theme.TextOnAccent", "");
            btnApplyGrad.Height = 24.0f;
            btnApplyGrad.FontSize = 12.0f;
            btnApplyGrad.HorizontalAlignment = HorizontalAlignment.Stretch;
            this.MarkButtonLocalChrome(btnApplyGrad);
            this._xamlInspectorGradientApply = btnApplyGrad;
            btnApplyGrad.Click += (object s, RoutedEventArgs e) => {
                self.ApplyXamlInspectorGradient(capId, activeBrushProp, capturedGradientToken, capturedGradientState);
            };
            UIElement.SetGridColumn(btnApplyGrad, 1);
            angleRow.AddChild(btnApplyGrad);
            brushStack.AddChild(angleRow);
        } else if (this._xamlInspBrushMode == "Resource") {
            var btnPickRes = this.MakeDropdownButton("Pick Scoped Brush", "Apply a verified Brush definition to " + activeBrushProp, "Theme.BgInput", "Theme.TextPrimary");
            btnPickRes.Height = 22.0f;
            btnPickRes.HorizontalAlignment = HorizontalAlignment.Stretch;
            btnPickRes.HorizontalContentAlignment = HorizontalAlignment.Stretch;
            btnPickRes.Padding = new Thickness(6.0f, 1.0f, 5.0f, 1.0f);
            this.SetDropdownButtonLabel(btnPickRes, "Pick Scoped Brush", "Theme.TextPrimary");
            this.MarkButtonLocalChrome(btnPickRes);
            btnPickRes.Click += (object s, RoutedEventArgs e) => {
                if (self._xamlResPickMenu != null && self._xamlResPickMenu.IsOpen &&
                    self.IsSameElement(self._xamlResPickMenu.PlacementTarget, btnPickRes)) {
                    self._xamlResPickMenu.IsOpen = false;
                    return;
                }
                if (self._xamlResPickMenu != null) {
                    self._xamlResPickMenu.IsOpen = false;
                    self._xamlResPickMenu.DisposeSubtree();
                    self._xamlResPickMenu = null;
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                string docVersion = self._xamlResourceDocumentToken;
                int shown = 0;
                if (self._xamlResKeys != null && self._xamlResIdentities != null) {
                    for (int pri = 0; pri < self._xamlResKeys.Length && pri < self._xamlResIdentities.Length && shown < 16; pri += 1) {
                        string entryRef = self._xamlResIdentities[pri];
                        string scope = self._xamlResScopes[pri];
                        if (!self.CanApplyXamlResourceRow(scope, self._xamlResKinds[pri], entryRef)) { continue; }
                        string prefix = self._xamlResFiles[pri] + ":" + EditorMath.IntToStr(self._xamlResLines[pri]);
                        var choice = new MenuItem(self._xamlResKeys[pri] + " [" + prefix + "]");
                        choice.Click += (object s2, RoutedEventArgs e2) => {
                            self.ApplyXamlResourceRow(entryRef, docVersion, capId, activeBrushProp);
                        };
                        cm.AddItem(choice);
                        shown += 1;
                    }
                }
                if (shown == 0) {
                    var empty = new MenuItem("No local or merged Brush definitions");
                    empty.IsEnabled = false;
                    cm.AddItem(empty);
                }
                self._xamlResPickMenu = cm;
                cm.PlacementTarget = btnPickRes;
                cm.IsOpen = true;
            };
            brushStack.AddChild(btnPickRes);
            brushStack.AddChild(this.MakeBlendPropRow(elemId, activeBrushProp, curBrushVal, curBrushSrc));
            if (this._xamlResKeys != null && this._xamlResIdentities != null && this._xamlResKeys.Length > 0) {
                string docVersion = this._xamlResourceDocumentToken;
                var resLookupStrip = new StackPanel();
                resLookupStrip.Orientation = Orientation.Vertical;
                resLookupStrip.Spacing = 2.0f;
                resLookupStrip.Margin = new Thickness(0.0f, 3.0f, 0.0f, 0.0f);
                int shownQuick = 0;
                for (int qri = 0; qri < this._xamlResKeys.Length && shownQuick < 4; qri += 1) {
                    string qk = this._xamlResKeys[qri];
                    string qv = (this._xamlResValues != null && qri < this._xamlResValues.Length) ? this._xamlResValues[qri] : "";
                    string qs = (this._xamlResScopes != null && qri < this._xamlResScopes.Length) ? this._xamlResScopes[qri] : "Local";
                    string qf = (this._xamlResFiles != null && qri < this._xamlResFiles.Length) ? this._xamlResFiles[qri] : "";
                    int ql = (this._xamlResLines != null && qri < this._xamlResLines.Length) ? this._xamlResLines[qri] : 1;
                    string entryRef = this._xamlResIdentities[qri];
                    bool canApply = this.CanApplyXamlResourceRow(qs, this._xamlResKinds[qri], entryRef);
                    var qRow = new Grid();
                    qRow.SetColumnDefinitions("12,Auto,*,Auto");
                    qRow.ColumnSpacing = 4.0f;
                    var sw = new Border();
                    sw.Width = 10.0f; sw.Height = 10.0f; sw.CornerRadius = new CornerRadius(2.0f);
                    if (qv.StartsWith("#") && (qv.Length == 7 || qv.Length == 9)) {
                        sw.Background = new SolidColorBrush(qv);
                    } else {
                        this.BindThemeBackground(sw, "Theme.Accent");
                    }
                    UIElement.SetGridColumn(sw, 0);
                    var scTb = new TextBlock(qs);
                    scTb.FontSize = 11.5f; scTb.FontWeight = "SemiBold";
                    scTb.VerticalAlignment = VerticalAlignment.Center;
                    this.BindThemeForeground(scTb, qs == "App" ? "Theme.Purple" : (qs == "Merged" ? "Theme.Warning" : "Theme.Info"));
                    UIElement.SetGridColumn(scTb, 1);
                    var qBtn = this.MakeTinyButton(qk, qf + ":" + EditorMath.IntToStr(ql) +
                        (canApply ? " | Apply to " + activeBrushProp : " | Read-only"), "Theme.BgInput", "Theme.TextSecondary", "");
                    qBtn.IsEnabled = canApply;
                    qBtn.Height = 22.0f; qBtn.FontSize = 11.5f; qBtn.HorizontalContentAlignment = HorizontalAlignment.Left;
                    this.MarkButtonLocalChrome(qBtn);
                    qBtn.Click += (object s, RoutedEventArgs e) => {
                        self.ApplyXamlResourceRow(entryRef, docVersion, capId, activeBrushProp);
                    };
                    UIElement.SetGridColumn(qBtn, 2);
                    var qJump = this.MakeIconButton("goto_code", "Jump to " + qk, "Theme.BgInput", "Theme.AccentHover", "");
                    qJump.Width = 22.0f; qJump.Height = 22.0f;
                    qJump.IsEnabled = entryRef.Length > 0;
                    this.MarkButtonLocalChrome(qJump);
                    qJump.Click += (object s, RoutedEventArgs e) => { self.GoToXamlResourceRow(entryRef); };
                    UIElement.SetGridColumn(qJump, 3);
                    qRow.AddChild(sw); qRow.AddChild(scTb); qRow.AddChild(qBtn); qRow.AddChild(qJump);
                    resLookupStrip.AddChild(qRow);
                    shownQuick += 1;
                }
                brushStack.AddChild(resLookupStrip);
            }
        } else {
            // Solid Mode: Reuse cached ColorPicker to avoid rebuilding 3 canvases + controls on every click
            this._solidPickerElemId = elemId;
            this._solidPickerProp = activeBrushProp;
            if (this._cachedSolidColorPicker == null) {
                var cp = new ColorPicker();
                cp.ShowInlineSpectrum = false;
                cp.ColorChanged += (object s, ValueEditLifecycleEventArgs ev) => {
                    if (self._suppressAnimInspectorSync) { return; }
                    if (ev.NewText != null && ev.NewText.StartsWith("#")) {
                        self.PreviewLiveAttrOnArtboard(self._solidPickerProp, 0.0f, ev.NewText);
                    }
                };
                cp.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                    if (self._suppressAnimInspectorSync) { return; }
                    if (ev.NewText != null && ev.NewText.Length > 0) {
                        self.CommitXamlAttrEdit(self._solidPickerElemId, self._solidPickerProp, ev.NewText);
                    }
                };
                this._cachedSolidColorPicker = cp;
            }
            ColorPicker solidPicker = this._cachedSolidColorPicker;
            solidPicker.PropertyPath = activeBrushProp;
            solidPicker.IsMixed = this.IsXamlPropMixed(activeBrushProp);
            this.ApplyHexToColorPicker(solidPicker, curBrushVal, "#FF007ACC");

            Border solidAnimFrame = this.WrapAnimatedInputFrame(solidPicker);
            var solidBottomTools = new Grid();
            solidBottomTools.SetColumnDefinitions("*,24,Auto");
            solidBottomTools.ColumnSpacing = 4.0f;
            UIElement.SetGridColumn(solidAnimFrame, 0);

            var btnEye = this.MakeIconButton("eyedropper", "Sample Color from Screen/Window (I)", "Theme.Transparent", "Theme.TextSecondary", "");
            btnEye.Width = 24.0f;
            btnEye.Height = 24.0f;
            btnEye.VerticalAlignment = VerticalAlignment.Center;
            this.MarkButtonLocalChrome(btnEye);
            btnEye.Click += (object s, RoutedEventArgs e) => {
                self.StartXamlColorEyedropper("brush");
            };
            this._btnXamlSolidEye = btnEye;
            this.SyncXamlEyedropperButtons();
            UIElement.SetGridColumn(btnEye, 1);

            Border solidDiam = this.BuildKeyframeDiamondButton(elemId, activeBrushProp, curBrushVal.Length > 0 ? curBrushVal : "#FF007ACC");
            Border solidPeg = this.BuildPropertyPegButton(elemId, activeBrushProp, curBrushSrc, curBrushVal);
            StackPanel solidMarkers = this.MakeAnimPegStrip(solidDiam, solidPeg);
            solidMarkers.VerticalAlignment = VerticalAlignment.Center;
            solidMarkers.Margin = new Thickness(0.0f);
            UIElement.SetGridColumn(solidMarkers, 2);

            this.RegisterAnimInspectorBinding(
                activeBrushProp, elemId, 3, solidPicker, solidAnimFrame, solidDiam, solidPeg, null,
                curBrushVal, 0.0f, curBrushVal.Length == 0, false, 0, curBrushSrc);

            solidBottomTools.AddChild(solidAnimFrame);
            solidBottomTools.AddChild(btnEye);
            solidBottomTools.AddChild(solidMarkers);
            brushStack.AddChild(solidBottomTools);

            // Clean 12-Column Uniform Swatch Grid (neutral charcoal grays + crisp Blend accents)
            var swatchGrid = new Grid();
            swatchGrid.SetColumnDefinitions("*,*,*,*,*,*,*,*,*,*,*,*");
            swatchGrid.ColumnSpacing = 2.5f;
            string[] paletteHex = new string[12];
            paletteHex[0] = "#00000000";
            paletteHex[1] = "#FF18181A";
            paletteHex[2] = "#FF252526";
            paletteHex[3] = "#FF333337";
            paletteHex[4] = "#FF525258";
            paletteHex[5] = "#FF9A9AA0";
            paletteHex[6] = "#FFFFFFFF";
            paletteHex[7] = "#FF007ACC";
            paletteHex[8] = "#FF3794FF";
            paletteHex[9] = "#FF3FB950";
            paletteHex[10] = "#FFD29922";
            paletteHex[11] = "#FFF14C4C";
            for (int pi = 0; pi < 12; pi += 1) {
                string hx = paletteHex[pi];
                string capHx = hx;
                bool isCurrSw = (curBrushVal.ToUpper() == hx);
                var swBtn = new Border();
                swBtn.Height = 16.0f;
                swBtn.CornerRadius = new CornerRadius(2.0f);
                swBtn.BorderThickness = new Thickness(isCurrSw ? 1.5f : 1.0f);
                swBtn.Background = new SolidColorBrush(hx == "#00000000" ? "#00000000" : hx);
                this.BindThemeBorder(swBtn, isCurrSw ? "Theme.AccentHover" : "Theme.Border");
                if (hx == "#00000000") {
                    swBtn.SetToolTip("Transparent (#00000000)");
                    CustomDrawElement transBlock = null;
                    transBlock = new CustomDrawElement((DrawingContext dc) => {
                        float tw = (transBlock != null && transBlock.ActualWidth > 2.0f) ? transBlock.ActualWidth : 22.0f;
                        float th = (transBlock != null && transBlock.ActualHeight > 2.0f) ? transBlock.ActualHeight : 14.0f;
                        self.DrawInspectorCheckerRect(dc, 0.0f, 0.0f, tw, th, 3.8f);
                    });
                    transBlock.HorizontalAlignment = HorizontalAlignment.Stretch;
                    transBlock.VerticalAlignment = VerticalAlignment.Stretch;
                    transBlock.ClipToBounds = true;
                    transBlock.IsHitTestVisible = false;
                    swBtn.Child = transBlock;
                }
                swBtn.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
                    self.CommitXamlAttrEdit(capId, activeBrushProp, capHx);
                    if (e != null) { e.Handled = true; }
                };
                UIElement.SetGridColumn(swBtn, pi);
                swatchGrid.AddChild(swBtn);
            }
            brushStack.AddChild(swatchGrid);
        }

        // Unified Surface Chrome (BorderThickness & CornerRadius paired right with BorderBrush!)
        if (this.SupportsBorderChromeXamlTag(safeTag) ||
            this.FindStagedXamlPropSource("CornerRadius") != 0 ||
            this.FindStagedXamlPropSource("BorderThickness") != 0) {
            brushStack.AddChild(this.MakeLinkedFourSideRow(
                elemId, "Border W", "BorderThickness",
                this.FindStagedXamlPropVal("BorderThickness", "0"),
                this.FindStagedXamlPropSource("BorderThickness"),
                this._xamlBorderExpanded4, "border", safeTag, line1));
            brushStack.AddChild(this.MakeLinkedFourSideRow(
                elemId, "Radius", "CornerRadius",
                this.FindStagedXamlPropVal("CornerRadius", "0"),
                this.FindStagedXamlPropSource("CornerRadius"),
                this._xamlRadiusExpanded4, "radius", safeTag, line1));
        }

        // Opacity, BlendMode & Glow
        brushStack.AddChild(this.MakeXamlScrubberRow(elemId, "Opacity", "Opacity", "α", 1.0f, 0.0f, 1.0f, 0.02f, 2, true));
        brushStack.AddChild(this.MakeDropdownEnumRow(elemId, "BlendMode", "Normal,Multiply,Screen,Additive",
            this.FindStagedXamlPropVal("BlendMode", "Normal"),
            this.FindStagedXamlPropSource("BlendMode"),
            this.IsXamlPropMixed("BlendMode")));
        brushStack.AddChild(this.MakeXamlScrubberRow(elemId, "Glow", "Glow", "G", 0.0f, 0.0f, 32.0f, 0.5f, 1, true));

        brushCard.Child = brushStack;
        this._xamlPropsPanel.AddChild(brushCard);
    }

    public Grid BuildXamlAlignmentMatrix(int elementId) {
        var self = this;
        var row = new Grid();
        row.SetColumnDefinitions("88,Auto,*");
        row.ColumnSpacing = 4.0f;
        var title = new TextBlock("Alignment");
        title.FontSize = 12.0f;
        title.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(title, "Theme.TextMuted");
        row.AddChild(title);

        var matrix = new Grid();
        matrix.SetColumnDefinitions("22,22,22");
        matrix.SetRowDefinitions("18,18,18");
        matrix.ColumnSpacing = 2.0f;
        matrix.RowSpacing = 2.0f;
        UIElement.SetGridColumn(matrix, 1);
        row.AddChild(matrix);
        string[] hs = "Left|Center|Right".Split("|");
        string[] vs = "Top|Center|Bottom".Split("|");
        string[] icons = "↖|↑|↗|←|·|→|↙|↓|↘".Split("|");
        string currentH = this.FindStagedXamlPropVal("HorizontalAlignment", "Stretch");
        string currentV = this.FindStagedXamlPropVal("VerticalAlignment", "Stretch");
        bool editable = this._xamlAnimationTarget == "Base" && !this._xamlVsmRecording &&
            !this._xamlSbPlaying && !this._xamlSbScrubPreviewActive && !this._xamlInlinePreviewOn && !this._isPlayMode;
        for (int v = 0; v < 3; v += 1) {
            for (int h = 0; h < 3; h += 1) {
                string nextH = hs[h];
                string nextV = vs[v];
                bool selected = currentH == nextH && currentV == nextV;
                var b = this.MakeTinyButton(icons[v * 3 + h], editable ? (nextV + " / " + nextH) : "Return to Base to align the selection",
                    selected ? "Theme.Accent" : "Theme.BgInput", selected ? "Theme.TextOnAccent" : "Theme.TextSecondary", "");
                b.Name = "XamlAlignment" + EditorMath.IntToStr(v) + "_" + EditorMath.IntToStr(h);
                b.Height = 18.0f;
                b.Padding = new Thickness(0.0f);
                b.IsEnabled = editable;
                UIElement.SetGridRow(b, v);
                UIElement.SetGridColumn(b, h);
                b.Click += (object s, RoutedEventArgs e) => {
                    self.DispatchCommand("xaml_set_alignment_pair",
                        self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(elementId)) +
                        self.EncodePayloadPair("extra.horizontal", nextH) + self.EncodePayloadPair("extra.vertical", nextV));
                };
                matrix.AddChild(b);
            }
        }

        // A stretch setting is independent per axis; it need not discard the
        // explicitly marked source of the other value.
        var stretches = new StackPanel();
        stretches.Spacing = 2.0f;
        UIElement.SetGridColumn(stretches, 2);
        row.AddChild(stretches);
        var both = this.MakeTinyButton("Stretch", "Stretch in both dimensions", "Theme.BgInput", "Theme.TextSecondary", "");
        both.Height = 19.0f;
        both.IsEnabled = editable;
        both.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_set_alignment_pair",
                self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(elementId)) +
                self.EncodePayloadPair("extra.horizontal", "Stretch") + self.EncodePayloadPair("extra.vertical", "Stretch"));
        };
        stretches.AddChild(both);
        var markers = new StackPanel();
        markers.Orientation = Orientation.Horizontal;
        markers.Spacing = 3.0f;
        var hMarker = this.BuildPropertyPegButton(elementId, "HorizontalAlignment",
            this.FindStagedXamlPropSource("HorizontalAlignment"), currentH);
        var vMarker = this.BuildPropertyPegButton(elementId, "VerticalAlignment",
            this.FindStagedXamlPropSource("VerticalAlignment"), currentV);
        markers.AddChild(new TextBlock("H")); markers.AddChild(hMarker);
        markers.AddChild(new TextBlock("V")); markers.AddChild(vMarker);
        stretches.AddChild(markers);
        return row;
    }

    public void AppendXamlLayoutInspectorCard(string safeTag, int elemId, int line1) {
        var self = this;
        int capId = elemId;
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle(this.LocText("XamlCatLayout", "Layout & Constraints")));
        var layoutCard = this.MakeCtxCardBorder();
        var layoutStack = new StackPanel();
        layoutStack.Orientation = Orientation.Vertical;
        layoutStack.Spacing = 5.0f;

        // 1. Parent Container Slot (Grid / Canvas / DockPanel) at top of Layout!
        if (this._xamlInspParentTag == "Grid") {
            layoutStack.AddChild(this.MakeCompactDualPropRow(elemId, "Row", "Grid.Row", "0", "Col", "Grid.Column", "0"));
            layoutStack.AddChild(this.MakeCompactDualPropRow(elemId, "RSp", "Grid.RowSpan", "1", "CSp", "Grid.ColumnSpan", "1"));
        } else if (this._xamlInspParentTag == "Canvas") {
            layoutStack.AddChild(this.MakeDualScrubberRow(elemId,
                "L", "Canvas.Left", 0.0f, -8192.0f, 8192.0f, 1.0f, 0,
                "T", "Canvas.Top", 0.0f, -8192.0f, 8192.0f, 1.0f, 0, true));
            layoutStack.AddChild(this.MakeDualScrubberRow(elemId,
                "R", "Canvas.Right", 0.0f, -8192.0f, 8192.0f, 1.0f, 0,
                "B", "Canvas.Bottom", 0.0f, -8192.0f, 8192.0f, 1.0f, 0, true));
        } else if (this._xamlInspParentTag == "DockPanel") {
            string[] dockVals = new string[4];
            dockVals[0] = "Left"; dockVals[1] = "Top"; dockVals[2] = "Right"; dockVals[3] = "Bottom";
            layoutStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Dock", "DockPanel.Dock", dockVals, dockVals, "Left"));
        }

        // 2. Alignment & Anchor Chains
        layoutStack.AddChild(this.BuildXamlAlignmentMatrix(elemId));

        var chainTopGrid = new Grid();
        chainTopGrid.SetColumnDefinitions("*,Auto");
        var chainRow = new StackPanel();
        chainRow.Orientation = Orientation.Horizontal;
        chainRow.Spacing = 3.0f;
        UIElement.SetGridColumn(chainRow, 0);
        var chainLbl = new TextBlock("Anchors:");
        chainLbl.FontSize = 11.5f;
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
                locked ? "Theme.AccentSubtle" : "Theme.Transparent",
                locked ? "Theme.AccentHover" : "Theme.TextMuted",
                "");
            chBtn.Height = 22.0f;
            chBtn.BorderThickness = new Thickness(0.0f);
            this.BindThemeBorder(chBtn, "Theme.Transparent");
            this.MarkButtonLocalChrome(chBtn);
            chBtn.Click += (object s, RoutedEventArgs e) => {
                string enc = self.EncodePayloadPair("entityId", EditorMath.IntToStr(capId)) +
                             self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(capId)) +
                             self.EncodePayloadPair("extra.edgeIndex", EditorMath.IntToStr(capEdge));
                self.DispatchCommand("xaml_toggle_anchor_chain", enc);
            };
            chainRow.AddChild(chBtn);
        }

        var autoSizeBtn = this.MakeIconButton("auto_size", "Clear Explicit Width & Height (Auto-Size)", "Theme.Transparent", "Theme.TextSecondary", "");
        autoSizeBtn.Width = 22.0f;
        autoSizeBtn.Height = 22.0f;
        this.MarkButtonLocalChrome(autoSizeBtn);
        UIElement.SetGridColumn(autoSizeBtn, 1);
        autoSizeBtn.Click += (object s, RoutedEventArgs e) => {
            self.RemoveXamlAttrEdit(capId, "Width");
            self.RemoveXamlAttrEdit(capId, "Height");
        };
        chainTopGrid.AddChild(chainRow);
        chainTopGrid.AddChild(autoSizeBtn);
        layoutStack.AddChild(chainTopGrid);

        // 3. Explicit & Constraint Dimensions (W/H, MinW/MaxW, MinH/MaxH)
        float defW = this._xamlAdornerW > 1.0f ? this._xamlAdornerW : 0.0f;
        float defH = this._xamlAdornerH > 1.0f ? this._xamlAdornerH : 0.0f;
        layoutStack.AddChild(this.MakeDualScrubberRow(elemId,
            "W", "Width", defW, 0.0f, 8192.0f, 1.0f, 0,
            "H", "Height", defH, 0.0f, 8192.0f, 1.0f, 0, true));
        layoutStack.AddChild(this.MakeDualScrubberRow(elemId,
            "MnW", "MinWidth", 0.0f, 0.0f, 8192.0f, 1.0f, 0,
            "MxW", "MaxWidth", 0.0f, 0.0f, 16384.0f, 1.0f, 0, true));
        layoutStack.AddChild(this.MakeDualScrubberRow(elemId,
            "MnH", "MinHeight", 0.0f, 0.0f, 8192.0f, 1.0f, 0,
            "MxH", "MaxHeight", 0.0f, 0.0f, 16384.0f, 1.0f, 0, true));

        // 4. Visual MARGIN Box + Linked [1 <-> 4] PADDING
        string curMargin = this.FindStagedXamlPropVal("Margin", "0,0,0,0");
        string curPadding = this.FindStagedXamlPropVal("Padding", "0,0,0,0");
        string rawWAttr = this.FindStagedXamlPropVal("Width", "");
        string rawHAttr = this.FindStagedXamlPropVal("Height", "");
        string curWStr = (rawWAttr.Length == 0 || rawWAttr == "Auto" || rawWAttr == "NaN")
            ? (this._xamlAdornerW > 1.0f ? EditorMath.IntToStr(EditorMath.RoundToInt(this._xamlAdornerW)) : "Auto")
            : this.FormatCleanNumberStr(rawWAttr);
        string curHStr = (rawHAttr.Length == 0 || rawHAttr == "Auto" || rawHAttr == "NaN")
            ? (this._xamlAdornerH > 1.0f ? EditorMath.IntToStr(EditorMath.RoundToInt(this._xamlAdornerH)) : "Auto")
            : this.FormatCleanNumberStr(rawHAttr);

        var outerBox = new Border();
        this.BindThemeBackground(outerBox, "Theme.BgCanvas");
        this.BindThemeBorder(outerBox, "Theme.Border");
        outerBox.BorderThickness = new Thickness(1.0f);
        outerBox.CornerRadius = new CornerRadius(3.0f);
        outerBox.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);

        var outerGrid = new Grid();
        outerGrid.SetRowDefinitions("22,34,22");
        outerGrid.SetColumnDefinitions("52,*,52");

        var mBadge = new TextBlock("MARGIN");
        mBadge.FontSize = 10.5f;
        mBadge.FontWeight = "SemiBold";
        this.BindThemeForeground(mBadge, "Theme.TextMuted");
        mBadge.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridRow(mBadge, 0);
        UIElement.SetGridColumn(mBadge, 0);
        outerGrid.AddChild(mBadge);

        NumericScrubber mTop = this.MakeMiniBoxSideScrubber(elemId, "Margin", curMargin, 1);
        UIElement.SetGridRow(mTop, 0);
        UIElement.SetGridColumn(mTop, 1);
        outerGrid.AddChild(mTop);

        Border marginPeg = this.BuildPropertyPegButton(elemId, "Margin", this.FindStagedXamlPropSource("Margin"), curMargin);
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
        this.BindThemeBorder(centerBox, "Theme.Border");
        centerBox.BorderThickness = new Thickness(1.0f);
        centerBox.CornerRadius = new CornerRadius(3.0f);
        centerBox.Margin = new Thickness(4.0f, 2.0f, 4.0f, 2.0f);
        var centerLbl = new TextBlock("<" + safeTag + "> " + curWStr + "x" + curHStr);
        centerLbl.FontSize = 11.5f;
        centerLbl.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas, Microsoft YaHei UI";
        centerLbl.HorizontalAlignment = HorizontalAlignment.Center;
        centerLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(centerLbl, "Theme.TextSecondary");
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

        int padSrc = this.FindStagedXamlPropSource("Padding");
        if (this.SupportsPaddingXamlTag(safeTag) || padSrc != 0) {
            layoutStack.AddChild(this.MakeLinkedFourSideRow(
                elemId, "Padding", "Padding", curPadding, padSrc,
                this._xamlPaddingExpanded4, "padding", safeTag, line1));
        }

        // 5. Layering (Panel.ZIndex on any child inside a container)
        if ((this._xamlInspParentTag != null && this._xamlInspParentTag.Length > 0) ||
            this.FindStagedXamlPropSource("Panel.ZIndex") != 0) {
            layoutStack.AddChild(this.MakeXamlScrubberRow(elemId, "Z-Index", "Panel.ZIndex", "Z", 0.0f, -1000.0f, 10000.0f, 1.0f, 0, true));
        }

        layoutCard.Child = layoutStack;
        this._xamlPropsPanel.AddChild(layoutCard);
    }

    public void AppendXamlSchemaAndTransformCards(string safeTag, int elemId, int line1) {
        var self = this;
        int capId = elemId;
        this.AppendXamlComponentProperties(elemId);

        // ====================================================================
        // Card 4: Schema-Driven Control-Specific Properties (Lazy Expandable)
        // ====================================================================
        if (this._xamlSchemaPropNames != null && this._xamlSchemaPropNames.Length > 0) {
            var nonCoreIndices = new int[0];
            for (int si = 0; si < this._xamlSchemaPropNames.Length; si += 1) {
                string spn = this._xamlSchemaPropNames[si];
                string spk = this._xamlSchemaPropKinds[si];
                string spv = this._xamlSchemaCurVals[si];
                if (this.IsExposedXamlComponentString(spn)) { continue; }
                if (this.IsCuratedForTag(safeTag, this._xamlInspParentTag, spn)) { continue; }
                if (spk == "Object" && (spv == null || spv.Length == 0)) { continue; }
                nonCoreIndices.Push(si);
            }
            if (nonCoreIndices.Length > 0) {
                string schToggleLbl = "<" + safeTag + "> " + this.LocText("XamlCatCommon", "Common Properties") + " (" + EditorMath.IntToStr(nonCoreIndices.Length) + ")";
                var btnToggleSchema = this.MakeTinyButton("", "Expand or Collapse Additional Editable Properties", "Theme.BgHeader", "Theme.TextSecondary", "");
                btnToggleSchema.Height = 24.0f;
                btnToggleSchema.FontSize = 12.0f;
                btnToggleSchema.HorizontalAlignment = HorizontalAlignment.Stretch;
                btnToggleSchema.HorizontalContentAlignment = HorizontalAlignment.Left;
                this.MarkButtonLocalChrome(btnToggleSchema);
                this.SetExpanderButtonContent(btnToggleSchema, this._xamlSchemaPropsExpanded, schToggleLbl, "Theme.TextSecondary");
                btnToggleSchema.Click += (object s, RoutedEventArgs e) => {
                    self._xamlSchemaPropsExpanded = !self._xamlSchemaPropsExpanded;
                    self.RebuildBlendXamlInspector(safeTag, capId, line1);
                };
                this._xamlPropsPanel.AddChild(btnToggleSchema);

                if (this._xamlSchemaPropsExpanded) {
                    var schCard = this.MakeCtxCardBorder();
                    var schStack = new StackPanel();
                    schStack.Orientation = Orientation.Vertical;
                    schStack.Spacing = 4.0f;
                    for (int r = 0; r < nonCoreIndices.Length; r += 1) {
                        schStack.AddChild(this.BuildSchemaDrivenPropRow(elemId, nonCoreIndices[r]));
                    }
                    schCard.Child = schStack;
                    this._xamlPropsPanel.AddChild(schCard);
                }
            }
        }

        // ====================================================================
        // Card 5A: Transform & 3D (Collapsed by default; active fields are signposted in the title)
        // ====================================================================
        bool has2dXf = (this.FindStagedXamlPropSource("RenderTransform") != 0 || this.FindStagedXamlPropSource("RenderTransformOrigin") != 0);
        bool has3dXf = (this._xaml3DOwner == elemId && this._xaml3DKind != 0);
        bool hasAnyXf = has2dXf || has3dXf;
        bool xfExpanded = this._xamlTransformCardExpanded;
        string xfTitle = this.LocText("XamlCatTransform3D", "Transform & 3D") + (has3dXf ? "  · 3D Active" : (has2dXf ? "  · Active" : ""));
        var btnToggleXf = this.MakeTinyButton("", "Expand or Collapse 2D / 3D Transform Properties", "Theme.BgHeader", hasAnyXf ? "Theme.AccentHover" : "Theme.TextSecondary", "");
        btnToggleXf.Name = "XamlInspectorTransformSection";
        btnToggleXf.Height = 24.0f;
        btnToggleXf.FontSize = 12.0f;
        btnToggleXf.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnToggleXf.HorizontalContentAlignment = HorizontalAlignment.Left;
        this.MarkButtonLocalChrome(btnToggleXf);
        this.SetExpanderButtonContent(btnToggleXf, xfExpanded, xfTitle, hasAnyXf ? "Theme.AccentHover" : "Theme.TextSecondary");
        btnToggleXf.Click += (object s, RoutedEventArgs e) => {
            self._xamlTransformCardUserToggled = true;
            self._xamlTransformCardExpanded = !xfExpanded;
            self.RebuildBlendXamlInspector(safeTag, capId, line1);
        };
        this._xamlPropsPanel.AddChild(btnToggleXf);

        if (xfExpanded) {
            var xfCard = this.MakeCtxCardBorder();
            var xfStack = new StackPanel();
            xfStack.Orientation = Orientation.Vertical;
            xfStack.Spacing = 4.0f;
            xfStack.AddChild(this.BuildBlend2DTransformWidget(elemId));
            this.AppendXamlTransform3D(xfStack, elemId);
            xfCard.Child = xfStack;
            this._xamlPropsPanel.AddChild(xfCard);
        }

        // ====================================================================
        // Card 5B: Effects, Clip & Style (Collapsed by default; active fields are signposted in the title)
        // ====================================================================
        bool hasVfx = (this._xamlVfxOwner == elemId && (this._xamlVfxHasClip || (this._xamlVfxSlots != null && this._xamlVfxSlots.Length > 0)));
        bool hasStyleOrMisc = (this.FindStagedXamlPropSource("ClipToBounds") != 0 ||
            this.FindStagedXamlPropSource("Style") != 0 ||
            this.FindStagedXamlPropSource("ToolTip") != 0 ||
            this.FindStagedXamlPropSource("Cursor") != 0);
        bool hasAnyFx = hasVfx || hasStyleOrMisc;
        bool fxExpanded = this._xamlEffectsCardExpanded;
        string fxTitle = this.LocText("XamlCatEffectsClip", "Effects, Clip & Style") + (hasVfx ? "  · FX Active" : (hasStyleOrMisc ? "  · Styled" : ""));
        var btnToggleFx = this.MakeTinyButton("", "Expand or Collapse Effects, Clip, Style & Custom Attributes", "Theme.BgHeader", hasAnyFx ? "Theme.AccentHover" : "Theme.TextSecondary", "");
        btnToggleFx.Height = 24.0f;
        btnToggleFx.FontSize = 12.0f;
        btnToggleFx.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnToggleFx.HorizontalContentAlignment = HorizontalAlignment.Left;
        this.MarkButtonLocalChrome(btnToggleFx);
        this.SetExpanderButtonContent(btnToggleFx, fxExpanded, fxTitle, hasAnyFx ? "Theme.AccentHover" : "Theme.TextSecondary");
        btnToggleFx.Click += (object s, RoutedEventArgs e) => {
            self._xamlEffectsCardUserToggled = true;
            self._xamlEffectsCardExpanded = !fxExpanded;
            self.RebuildBlendXamlInspector(safeTag, capId, line1);
        };
        this._xamlPropsPanel.AddChild(btnToggleFx);

        if (!fxExpanded) {
            return;
        }
        var dataCard = this.MakeCtxCardBorder();
        var dataStack = new StackPanel();
        dataStack.Orientation = Orientation.Vertical;
        dataStack.Spacing = 4.0f;

        dataStack.AddChild(this.MakeCompactBoolRow(elemId, "Clip Bounds", "ClipToBounds",
            this.FindStagedXamlPropVal("ClipToBounds", "False"),
            this.FindStagedXamlPropSource("ClipToBounds"),
            this.IsXamlPropMixed("ClipToBounds")));
        this.AppendXamlVfxEditor(dataStack, elemId);
        dataStack.AddChild(this.MakeStylePickerRow(elemId,
            this.FindStagedXamlPropVal("Style", ""),
            this.FindStagedXamlPropSource("Style")));
        dataStack.AddChild(this.MakeBlendPropRow(elemId, "ToolTip",
            this.FindStagedXamlPropVal("ToolTip", ""),
            this.FindStagedXamlPropSource("ToolTip")));
        dataStack.AddChild(this.MakeDropdownEnumRow(elemId, "Cursor",
            "Arrow,Hand,IBeam,Cross,SizeWE,SizeNS,SizeNWSE,SizeNESW,SizeAll,Wait,No",
            this.FindStagedXamlPropVal("Cursor", "Arrow"),
            this.FindStagedXamlPropSource("Cursor"),
            this.IsXamlPropMixed("Cursor")));
        if (this.FindStagedXamlPropSource("Command") != 0 && !this.SupportsCommandXamlTag(safeTag)) {
            dataStack.AddChild(this.MakeCommandPickerRow(elemId,
                this.FindStagedXamlPropVal("Command", ""),
                this.FindStagedXamlPropSource("Command")));
        }

        if (this._xamlPropNames != null) {
            for (int pi = 0; pi < this._xamlPropNames.Length; pi += 1) {
                if (!this._xamlPropExplicit[pi]) { continue; }
                string pn = this._xamlPropNames[pi];
                if (this.IsExposedXamlComponentString(pn)) { continue; }
                if (this.IsCuratedForTag(safeTag, this._xamlInspParentTag, pn)) { continue; }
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
        var btnAddAttr = this.MakeIconButton("add", "Add or Update Custom XAML Attribute", "Theme.AccentSubtle", "Theme.AccentHover", "");
        btnAddAttr.Width = 24.0f;
        btnAddAttr.Height = 24.0f;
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

    public bool SelectedXamlHasDataBinding() {
        if (this._xamlPropVals == null) { return false; }
        for (int i = 0; i < this._xamlPropVals.Length; i += 1) {
            string v = this._xamlPropVals[i];
            if (v != null && (v.StartsWith("{Binding") || v.StartsWith("{x:Bind") || v.StartsWith("{Bind"))) {
                return true;
            }
        }
        return false;
    }

    public StackPanel BuildXamlGridTracksEditor(int elemId) {
        var self = this;
        int capGrid = elemId;
        float stageW = this._xamlDesignW > 10.0f ? this._xamlDesignW : 800.0f;
        float stageH = this._xamlDesignH > 10.0f ? this._xamlDesignH : 450.0f;

        var host = new StackPanel();
        host.Orientation = Orientation.Vertical;
        host.Spacing = 4.0f;

        for (int axis = 0; axis < 2; axis += 1) {
            bool isCol = (axis == 1);
            string capColStr = isCol ? "1" : "0";
            var trackIndices = new int[0];
            var trackSpecs = new string[0];
            if (this._xamlActiveGridId == elemId && this._xamlTrackSpecs != null &&
                this._xamlTrackIsCol != null && this._xamlTrackIndices != null) {
                for (int ti = 0; ti < this._xamlTrackSpecs.Length && ti < this._xamlTrackIsCol.Length; ti += 1) {
                    if (this._xamlTrackIsCol[ti] == isCol) {
                        trackIndices.Push(this._xamlTrackIndices[ti]);
                        trackSpecs.Push(this._xamlTrackSpecs[ti]);
                    }
                }
            }

            var hdr = new Grid();
            hdr.SetColumnDefinitions("*,Auto");
            string axisTitle = (isCol ? "Columns (" : "Rows (") + EditorMath.IntToStr(trackSpecs.Length > 0 ? trackSpecs.Length : 1) + ")";
            var axisLbl = new TextBlock(axisTitle);
            axisLbl.FontSize = 11.5f;
            axisLbl.FontWeight = "SemiBold";
            axisLbl.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(axisLbl, "Theme.TextSecondary");
            UIElement.SetGridColumn(axisLbl, 0);

            string addLbl = isCol ? this.LocText("BtnAddGridCol", "+ Col") : this.LocText("BtnAddGridRow", "+ Row");
            var btnAddTrack = this.MakeInspectorActionButton("add", addLbl,
                isCol ? "Add ColumnDefinition (1*)" : "Add RowDefinition (1*)",
                "Theme.AccentSubtle", "Theme.AccentHover", "");
            btnAddTrack.Height = 20.0f;
            btnAddTrack.FontSize = 10.5f;
            btnAddTrack.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
            this.MarkButtonLocalChrome(btnAddTrack);
            btnAddTrack.Click += (object s, RoutedEventArgs e) => {
                string encAdd = self.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(capGrid)) +
                                self.EncodePayloadPair("extra.isColumn", capColStr) +
                                self.EncodePayloadPair("textPayload", "1*");
                self.DispatchCommand("xaml_add_grid_track", encAdd);
            };
            UIElement.SetGridColumn(btnAddTrack, 1);
            hdr.AddChild(axisLbl);
            hdr.AddChild(btnAddTrack);
            host.AddChild(hdr);

            for (int r = 0; r < trackSpecs.Length; r += 1) {
                int capIdx = trackIndices[r];
                string curSpec = trackSpecs[r] == null ? "1*" : trackSpecs[r];
                var committedSpec = new string[1];
                committedSpec[0] = curSpec;

                var trRow = new Grid();
                trRow.SetColumnDefinitions("28,*,42,20");
                trRow.ColumnSpacing = 3.0f;

                var idxBadge = new TextBlock((isCol ? "C" : "R") + EditorMath.IntToStr(capIdx));
                idxBadge.FontSize = 11.0f;
                idxBadge.FontFamily = "JetBrains Mono, Cascadia Mono, Consolas";
                idxBadge.VerticalAlignment = VerticalAlignment.Center;
                this.BindThemeForeground(idxBadge, "Theme.TextMuted");
                UIElement.SetGridColumn(idxBadge, 0);

                TextBox specBox = this.MakeCompactXamlTextBox(curSpec, "1* / Auto / px", 11.5f);
                specBox.Height = 22.0f;
                specBox.KeyDown += (object s, KeyEventArgs ke) => {
                    if (ke.Key == KeyCode.Enter) {
                        string ns = specBox.Text == null ? "" : specBox.Text.Trim();
                        if (ns.Length > 0 && ns != committedSpec[0]) {
                            committedSpec[0] = ns;
                            string encSet = self.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(capGrid)) +
                                            self.EncodePayloadPair("extra.isColumn", capColStr) +
                                            self.EncodePayloadPair("extra.trackIndex", EditorMath.IntToStr(capIdx)) +
                                            self.EncodePayloadPair("extra.newLengthPx", "-3") +
                                            self.EncodePayloadPair("floatVal", "-3") +
                                            self.EncodePayloadPair("textPayload", ns) +
                                            self.EncodePayloadPair("extra.canvasW", self.FloatToStr(stageW)) +
                                            self.EncodePayloadPair("extra.canvasH", self.FloatToStr(stageH));
                            self.DispatchCommand("xaml_resize_grid_track", encSet);
                        }
                        ke.Handled = true;
                    }
                };
                specBox.LostFocus += (object s, RoutedEventArgs re) => {
                    string ns = specBox.Text == null ? "" : specBox.Text.Trim();
                    if (ns.Length > 0 && ns != committedSpec[0]) {
                        committedSpec[0] = ns;
                        string encSet = self.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(capGrid)) +
                                        self.EncodePayloadPair("extra.isColumn", capColStr) +
                                        self.EncodePayloadPair("extra.trackIndex", EditorMath.IntToStr(capIdx)) +
                                        self.EncodePayloadPair("extra.newLengthPx", "-3") +
                                        self.EncodePayloadPair("floatVal", "-3") +
                                        self.EncodePayloadPair("textPayload", ns) +
                                        self.EncodePayloadPair("extra.canvasW", self.FloatToStr(stageW)) +
                                        self.EncodePayloadPair("extra.canvasH", self.FloatToStr(stageH));
                        self.DispatchCommand("xaml_resize_grid_track", encSet);
                    }
                };
                UIElement.SetGridColumn(specBox, 1);

                string modeShort = curSpec.EndsWith("*") ? "Star" : (curSpec.ToLower() == "auto" ? "Auto" : "Px");
                var btnCycle = this.MakeTinyButton(modeShort, "Cycle Track Mode (1* <-> px <-> Auto)", "Theme.BgInput", "Theme.Info", "");
                btnCycle.Height = 22.0f;
                btnCycle.FontSize = 10.5f;
                btnCycle.Padding = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);
                this.MarkButtonLocalChrome(btnCycle);
                btnCycle.Click += (object s, RoutedEventArgs e) => {
                    string encCyc = self.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(capGrid)) +
                                    self.EncodePayloadPair("extra.isColumn", capColStr) +
                                    self.EncodePayloadPair("extra.trackIndex", EditorMath.IntToStr(capIdx)) +
                                    self.EncodePayloadPair("extra.canvasW", self.FloatToStr(stageW)) +
                                    self.EncodePayloadPair("extra.canvasH", self.FloatToStr(stageH));
                    self.DispatchCommand("xaml_cycle_grid_track", encCyc);
                };
                UIElement.SetGridColumn(btnCycle, 2);

                var btnDelTr = this.MakeIconButton("trash", "Delete Track", "Theme.Transparent", "Theme.Danger", "");
                btnDelTr.Width = 20.0f;
                btnDelTr.Height = 22.0f;
                this.MarkButtonLocalChrome(btnDelTr);
                btnDelTr.Click += (object s, RoutedEventArgs e) => {
                    string encDel = self.EncodePayloadPair("extra.gridId", EditorMath.IntToStr(capGrid)) +
                                    self.EncodePayloadPair("extra.isColumn", capColStr) +
                                    self.EncodePayloadPair("extra.trackIndex", EditorMath.IntToStr(capIdx));
                    self.DispatchCommand("xaml_delete_grid_track", encDel);
                };
                UIElement.SetGridColumn(btnDelTr, 3);

                trRow.AddChild(idxBadge);
                trRow.AddChild(specBox);
                trRow.AddChild(btnCycle);
                trRow.AddChild(btnDelTr);
                host.AddChild(trRow);
            }
        }
        return host;
    }

    public void AppendXamlElementPrimaryCard(string safeTag, int elemId, int line1) {
        var self = this;
        string secTitle = "";
        var pStack = new StackPanel();
        pStack.Orientation = Orientation.Vertical;
        pStack.Spacing = 4.0f;

        if (safeTag == "Window" || safeTag == "UserControl" || safeTag == "Page") {
            secTitle = this.LocText("XamlCatArtboard", "Artboard & Document");
            if (safeTag == "Window" || safeTag == "Page") {
                pStack.AddChild(this.MakeBlendPropRow(elemId, "Title", this.FindStagedXamlPropVal("Title", ""), this.FindStagedXamlPropSource("Title")));
            }
            var dSizeGrid = new Grid();
            dSizeGrid.SetColumnDefinitions("88,*,4,*");
            dSizeGrid.ColumnSpacing = 3.0f;
            var dLbl = new TextBlock("Design Size");
            dLbl.FontSize = 12.0f;
            dLbl.VerticalAlignment = VerticalAlignment.Center;
            dLbl.SetToolTip("d:DesignWidth × d:DesignHeight (Artboard stage resolution)");
            this.BindThemeForeground(dLbl, "Theme.TextMuted");
            UIElement.SetGridColumn(dLbl, 0);

            var scDw = new NumericScrubber();
            scDw.IsCompact = true; scDw.Height = 22.0f; scDw.Label = "DW"; scDw.Minimum = 64.0f; scDw.Maximum = 7680.0f; scDw.Step = 10.0f; scDw.Decimals = 0;
            scDw.Value = this._xamlDesignW > 10.0f ? this._xamlDesignW : 800.0f;
            scDw.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                float nh = self._xamlDesignH > 10.0f ? self._xamlDesignH : 450.0f;
                string enc = self.EncodePayloadPair("extra.designW", self.FloatToStr(ev.NewValue)) +
                             self.EncodePayloadPair("extra.designH", self.FloatToStr(nh)) +
                             self.EncodePayloadPair("extra.editPhase", "2");
                self.DispatchCommand("xaml_set_artboard_design_size", enc);
            };
            UIElement.SetGridColumn(scDw, 1);

            var scDh = new NumericScrubber();
            scDh.IsCompact = true; scDh.Height = 22.0f; scDh.Label = "DH"; scDh.Minimum = 64.0f; scDh.Maximum = 4320.0f; scDh.Step = 10.0f; scDh.Decimals = 0;
            scDh.Value = this._xamlDesignH > 10.0f ? this._xamlDesignH : 450.0f;
            scDh.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                float nw = self._xamlDesignW > 10.0f ? self._xamlDesignW : 800.0f;
                string enc = self.EncodePayloadPair("extra.designW", self.FloatToStr(nw)) +
                             self.EncodePayloadPair("extra.designH", self.FloatToStr(ev.NewValue)) +
                             self.EncodePayloadPair("extra.editPhase", "2");
                self.DispatchCommand("xaml_set_artboard_design_size", enc);
            };
            UIElement.SetGridColumn(scDh, 3);
            dSizeGrid.AddChild(dLbl); dSizeGrid.AddChild(scDw); dSizeGrid.AddChild(scDh);
            pStack.AddChild(dSizeGrid);

            string[] fdVals = new string[2]; fdVals[0] = "LeftToRight"; fdVals[1] = "RightToLeft";
            string[] fdLbls = new string[2]; fdLbls[0] = "LTR"; fdLbls[1] = "RTL";
            pStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Flow Dir", "FlowDirection", fdVals, fdLbls, "LeftToRight"));
        } else if (safeTag == "Grid") {
            secTitle = this.LocText("XamlCatGridTracks", "Grid Tracks & Spacing");
            pStack.AddChild(this.BuildXamlGridTracksEditor(elemId));
            pStack.AddChild(this.MakeDualScrubberRow(elemId,
                "RGap", "RowSpacing", 0.0f, 0.0f, 256.0f, 1.0f, 0,
                "CGap", "ColumnSpacing", 0.0f, 0.0f, 256.0f, 1.0f, 0, true));
            pStack.AddChild(this.MakeCompactBoolRow(elemId, "Grid Lines", "ShowGridLines",
                this.FindStagedXamlPropVal("ShowGridLines", "False"),
                this.FindStagedXamlPropSource("ShowGridLines"),
                this.IsXamlPropMixed("ShowGridLines")));
        } else if (safeTag == "StackPanel") {
            secTitle = this.LocText("XamlCatPanelLayout", "Container Flow");
            string[] oriVals = new string[2]; oriVals[0] = "Vertical"; oriVals[1] = "Horizontal";
            string[] oriIcons = new string[2]; oriIcons[0] = "orient_v"; oriIcons[1] = "orient_h";
            pStack.AddChild(this.MakeIconEnumRow(elemId, "Orientation", "Orientation", oriVals, oriIcons, oriVals, "Vertical"));
            pStack.AddChild(this.MakeXamlScrubberRow(elemId, "Spacing", "Spacing", "S", 0.0f, 0.0f, 256.0f, 1.0f, 0, true));
        } else if (safeTag == "WrapPanel") {
            secTitle = this.LocText("XamlCatPanelLayout", "Container Flow");
            string[] oriVals = new string[2]; oriVals[0] = "Horizontal"; oriVals[1] = "Vertical";
            string[] oriIcons = new string[2]; oriIcons[0] = "orient_h"; oriIcons[1] = "orient_v";
            pStack.AddChild(this.MakeIconEnumRow(elemId, "Orientation", "Orientation", oriVals, oriIcons, oriVals, "Horizontal"));
            pStack.AddChild(this.MakeXamlScrubberRow(elemId, "Spacing", "Spacing", "S", 0.0f, 0.0f, 256.0f, 1.0f, 0, true));
            pStack.AddChild(this.MakeDualScrubberRow(elemId,
                "ItmW", "ItemWidth", 0.0f, 0.0f, 4096.0f, 1.0f, 0,
                "ItmH", "ItemHeight", 0.0f, 0.0f, 4096.0f, 1.0f, 0, true));
        } else if (safeTag == "DockPanel") {
            secTitle = this.LocText("XamlCatPanelLayout", "Container Flow");
            pStack.AddChild(this.MakeCompactBoolRow(elemId, "Last Fill", "LastChildFill",
                this.FindStagedXamlPropVal("LastChildFill", "True"),
                this.FindStagedXamlPropSource("LastChildFill"),
                this.IsXamlPropMixed("LastChildFill")));
        } else if (safeTag == "UniformGrid") {
            secTitle = this.LocText("XamlCatPanelLayout", "Container Flow");
            pStack.AddChild(this.MakeDualScrubberRow(elemId,
                "Rows", "Rows", 0.0f, 0.0f, 64.0f, 1.0f, 0,
                "Cols", "Columns", 0.0f, 0.0f, 64.0f, 1.0f, 0, true));
            pStack.AddChild(this.MakeDualScrubberRow(elemId,
                "1stC", "FirstColumn", 0.0f, 0.0f, 64.0f, 1.0f, 0,
                "Gap", "Spacing", 0.0f, 0.0f, 256.0f, 1.0f, 0, true));
        } else if (safeTag == "ScrollViewer") {
            secTitle = this.LocText("XamlCatPanelLayout", "Container Flow");
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "VerticalScrollBarVisibility", "Disabled,Auto,Hidden,Visible",
                this.FindStagedXamlPropVal("VerticalScrollBarVisibility", "Auto"),
                this.FindStagedXamlPropSource("VerticalScrollBarVisibility"),
                this.IsXamlPropMixed("VerticalScrollBarVisibility")));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "HorizontalScrollBarVisibility", "Disabled,Auto,Hidden,Visible",
                this.FindStagedXamlPropVal("HorizontalScrollBarVisibility", "Disabled"),
                this.FindStagedXamlPropSource("HorizontalScrollBarVisibility"),
                this.IsXamlPropMixed("HorizontalScrollBarVisibility")));
            pStack.AddChild(this.MakeCompactBoolRow(elemId, "Item Scroll", "CanContentScroll",
                this.FindStagedXamlPropVal("CanContentScroll", "False"),
                this.FindStagedXamlPropSource("CanContentScroll"),
                this.IsXamlPropMixed("CanContentScroll")));
        } else if (safeTag == "Viewbox") {
            secTitle = this.LocText("XamlCatPanelLayout", "Container Flow");
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "Stretch", "None,Fill,Uniform,UniformToFill",
                this.FindStagedXamlPropVal("Stretch", "Uniform"),
                this.FindStagedXamlPropSource("Stretch"),
                this.IsXamlPropMixed("Stretch")));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "StretchDirection", "Both,UpOnly,DownOnly",
                this.FindStagedXamlPropVal("StretchDirection", "Both"),
                this.FindStagedXamlPropSource("StretchDirection"),
                this.IsXamlPropMixed("StretchDirection")));
        } else if (safeTag == "TextBlock") {
            secTitle = this.LocText("XamlCatTypography", "Typography & Text");
            pStack.AddChild(this.MakeBlendPropRow(elemId, "Text", this.FindStagedXamlPropVal("Text", ""), this.FindStagedXamlPropSource("Text")));
            var richRow = new StackPanel();
            richRow.Orientation = Orientation.Horizontal;
            richRow.Spacing = 4.0f;
            richRow.Margin = new Thickness(0.0f, 1.0f, 0.0f, 2.0f);
            var selfRich = this;
            int richElemId = elemId;
            var btnRichRun = this.MakeTinyButton("+ Rich Run", "Append styled inline <Run> inside this TextBlock",
                "Theme.BgInput", "Theme.AccentHover", "");
            btnRichRun.Click += (object s, RoutedEventArgs e) => {
                selfRich.DispatchCommand("xaml_insert_rich_run",
                    selfRich.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(richElemId)));
            };
            richRow.AddChild(btnRichRun);
            pStack.AddChild(richRow);
            pStack.AddChild(this.MakeFontFamilyPresetRow(elemId));
            pStack.AddChild(this.MakeFontSizePresetRow(elemId));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "FontWeight", "Light,Normal,Medium,SemiBold,Bold,ExtraBold",
                this.FindStagedXamlPropVal("FontWeight", "Normal"),
                this.FindStagedXamlPropSource("FontWeight"),
                this.IsXamlPropMixed("FontWeight")));
            string[] fsVals = new string[2]; fsVals[0] = "Normal"; fsVals[1] = "Italic";
            pStack.AddChild(this.MakeSegmentedEnumRow(elemId, "FontStyle", "FontStyle", fsVals, fsVals, "Normal"));
            string[] taVals = new string[4]; taVals[0] = "Left"; taVals[1] = "Center"; taVals[2] = "Right"; taVals[3] = "Justify";
            string[] taShort = new string[4]; taShort[0] = "Left"; taShort[1] = "Center"; taShort[2] = "Right"; taShort[3] = "Justify";
            pStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Text Align", "TextAlignment", taVals, taShort, "Left"));
            string[] twVals = new string[2]; twVals[0] = "NoWrap"; twVals[1] = "Wrap";
            pStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Wrapping", "TextWrapping", twVals, twVals, "NoWrap"));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "TextTrimming", "None,CharacterEllipsis,WordEllipsis",
                this.FindStagedXamlPropVal("TextTrimming", "None"),
                this.FindStagedXamlPropSource("TextTrimming"),
                this.IsXamlPropMixed("TextTrimming")));
            pStack.AddChild(this.MakeDualScrubberRow(elemId,
                "LnH", "LineHeight", 0.0f, 0.0f, 512.0f, 1.0f, 1,
                "Trk", "CharacterSpacing", 0.0f, -20.0f, 100.0f, 0.5f, 1, true));
            pStack.AddChild(this.MakeXamlScrubberRow(elemId, "MaxLines", "MaxLines", "#", 0.0f, 0.0f, 1000.0f, 1.0f, 0, true));
        } else if (safeTag == "TextBox" || safeTag == "PasswordBox") {
            secTitle = this.LocText("XamlCatInput", "Input & Typography");
            if (safeTag == "TextBox") {
                pStack.AddChild(this.MakeBlendPropRow(elemId, "Text", this.FindStagedXamlPropVal("Text", ""), this.FindStagedXamlPropSource("Text")));
            } else {
                pStack.AddChild(this.MakeBlendPropRow(elemId, "PasswordChar", this.FindStagedXamlPropVal("PasswordChar", "●"), this.FindStagedXamlPropSource("PasswordChar")));
            }
            pStack.AddChild(this.MakeBlendPropRow(elemId, "PlaceholderText", this.FindStagedXamlPropVal("PlaceholderText", ""), this.FindStagedXamlPropSource("PlaceholderText")));
            if (safeTag == "TextBox") {
                pStack.AddChild(this.MakeDualBoolToggleRow(elemId, "ReadOnly", "IsReadOnly", false, "Multiline", "AcceptsReturn", false));
            }
            pStack.AddChild(this.MakeXamlScrubberRow(elemId, "MaxLength", "MaxLength", "#", 0.0f, 0.0f, 65536.0f, 1.0f, 0, true));
            pStack.AddChild(this.MakeFontFamilyPresetRow(elemId));
            pStack.AddChild(this.MakeFontSizePresetRow(elemId));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "FontWeight", "Light,Normal,Medium,SemiBold,Bold",
                this.FindStagedXamlPropVal("FontWeight", "Normal"),
                this.FindStagedXamlPropSource("FontWeight"),
                this.IsXamlPropMixed("FontWeight")));
            if (safeTag == "TextBox") {
                string[] taVals = new string[3]; taVals[0] = "Left"; taVals[1] = "Center"; taVals[2] = "Right";
                string[] taIcons = new string[3]; taIcons[0] = "text_left"; taIcons[1] = "text_center"; taIcons[2] = "text_right";
                pStack.AddChild(this.MakeIconEnumRow(elemId, "Text Align", "TextAlignment", taVals, taIcons, taVals, "Left"));
                string[] twVals = new string[2]; twVals[0] = "NoWrap"; twVals[1] = "Wrap";
                pStack.AddChild(this.MakeSegmentedEnumRow(elemId, "Wrapping", "TextWrapping", twVals, twVals, "NoWrap"));
            }
        } else if (safeTag == "Button" || safeTag == "RepeatButton" || safeTag == "ToggleButton" ||
                   safeTag == "CheckBox" || safeTag == "RadioButton" || safeTag == "Label" ||
                   safeTag == "GroupBox" || safeTag == "Expander" || safeTag == "TabItem") {
            secTitle = this.LocText("XamlCatContent", "Content & Interaction");
            bool usesHeader = (safeTag == "GroupBox" || safeTag == "Expander" || safeTag == "TabItem");
            string mainProp = usesHeader ? "Header" : "Content";
            pStack.AddChild(this.MakeBlendPropRow(elemId, mainProp, this.FindStagedXamlPropVal(mainProp, ""), this.FindStagedXamlPropSource(mainProp)));
            if (safeTag == "ToggleButton" || safeTag == "CheckBox" || safeTag == "RadioButton") {
                pStack.AddChild(this.MakeCompactBoolRow(elemId, "IsChecked", "IsChecked",
                    this.FindStagedXamlPropVal("IsChecked", "False"),
                    this.FindStagedXamlPropSource("IsChecked"),
                    this.IsXamlPropMixed("IsChecked")));
                if (safeTag == "RadioButton") {
                    pStack.AddChild(this.MakeBlendPropRow(elemId, "GroupName", this.FindStagedXamlPropVal("GroupName", ""), this.FindStagedXamlPropSource("GroupName")));
                }
            } else if (safeTag == "Expander") {
                pStack.AddChild(this.MakeCompactBoolRow(elemId, "IsExpanded", "IsExpanded",
                    this.FindStagedXamlPropVal("IsExpanded", "True"),
                    this.FindStagedXamlPropSource("IsExpanded"),
                    this.IsXamlPropMixed("IsExpanded")));
                pStack.AddChild(this.MakeDropdownEnumRow(elemId, "ExpandDirection", "Down,Up,Left,Right",
                    this.FindStagedXamlPropVal("ExpandDirection", "Down"),
                    this.FindStagedXamlPropSource("ExpandDirection"),
                    this.IsXamlPropMixed("ExpandDirection")));
            }
            if (this.SupportsCommandXamlTag(safeTag)) {
                pStack.AddChild(this.MakeCommandPickerRow(elemId, this.FindStagedXamlPropVal("Command", ""), this.FindStagedXamlPropSource("Command")));
                pStack.AddChild(this.MakeBlendPropRow(elemId, "CommandParameter", this.FindStagedXamlPropVal("CommandParameter", ""), this.FindStagedXamlPropSource("CommandParameter")));
            }
            string[] hcVals = new string[4]; hcVals[0] = "Left"; hcVals[1] = "Center"; hcVals[2] = "Right"; hcVals[3] = "Stretch";
            string[] hcIcons = new string[4]; hcIcons[0] = "align_left"; hcIcons[1] = "align_center_h"; hcIcons[2] = "align_right"; hcIcons[3] = "align_stretch_h";
            pStack.AddChild(this.MakeIconEnumRow(elemId, "Content H", "HorizontalContentAlignment", hcVals, hcIcons, hcVals, "Center"));
            string[] vcVals = new string[4]; vcVals[0] = "Top"; vcVals[1] = "Center"; vcVals[2] = "Bottom"; vcVals[3] = "Stretch";
            string[] vcIcons = new string[4]; vcIcons[0] = "align_top"; vcIcons[1] = "align_center_v"; vcIcons[2] = "align_bottom"; vcIcons[3] = "align_stretch_v";
            pStack.AddChild(this.MakeIconEnumRow(elemId, "Content V", "VerticalContentAlignment", vcVals, vcIcons, vcVals, "Center"));
            pStack.AddChild(this.MakeFontFamilyPresetRow(elemId));
            pStack.AddChild(this.MakeFontSizePresetRow(elemId));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "FontWeight", "Light,Normal,Medium,SemiBold,Bold",
                this.FindStagedXamlPropVal("FontWeight", "Normal"),
                this.FindStagedXamlPropSource("FontWeight"),
                this.IsXamlPropMixed("FontWeight")));
        } else if (safeTag == "Image" || safeTag == "RenderTargetView") {
            secTitle = this.LocText("XamlCatMedia", "Image & Media");
            pStack.AddChild(this.MakeBlendPropRow(elemId, "Source", this.FindStagedXamlPropVal("Source", ""), this.FindStagedXamlPropSource("Source")));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "Stretch", "None,Fill,Uniform,UniformToFill",
                this.FindStagedXamlPropVal("Stretch", "Uniform"),
                this.FindStagedXamlPropSource("Stretch"),
                this.IsXamlPropMixed("Stretch")));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "StretchDirection", "Both,UpOnly,DownOnly",
                this.FindStagedXamlPropVal("StretchDirection", "Both"),
                this.FindStagedXamlPropSource("StretchDirection"),
                this.IsXamlPropMixed("StretchDirection")));
        } else if (safeTag == "Slider" || safeTag == "ProgressBar" || safeTag == "ScrollBar") {
            secTitle = this.LocText("XamlCatRange", "Range & Value");
            pStack.AddChild(this.MakeXamlScrubberRow(elemId, "Value", "Value", "V", 50.0f, -100000.0f, 100000.0f, 1.0f, 1, false));
            pStack.AddChild(this.MakeDualScrubberRow(elemId,
                "Min", "Minimum", 0.0f, -100000.0f, 100000.0f, 1.0f, 1,
                "Max", "Maximum", 100.0f, -100000.0f, 100000.0f, 1.0f, 1, false));
            string[] oriVals = new string[2]; oriVals[0] = "Horizontal"; oriVals[1] = "Vertical";
            string[] oriIcons = new string[2]; oriIcons[0] = "orient_h"; oriIcons[1] = "orient_v";
            pStack.AddChild(this.MakeIconEnumRow(elemId, "Orientation", "Orientation", oriVals, oriIcons, oriVals, "Horizontal"));
            if (safeTag == "ProgressBar") {
                pStack.AddChild(this.MakeCompactBoolRow(elemId, "Indeterminate", "IsIndeterminate",
                    this.FindStagedXamlPropVal("IsIndeterminate", "False"),
                    this.FindStagedXamlPropSource("IsIndeterminate"),
                    this.IsXamlPropMixed("IsIndeterminate")));
            }
            pStack.AddChild(this.MakeDualScrubberRow(elemId,
                "SmCh", "SmallChange", 1.0f, 0.0f, 10000.0f, 0.5f, 2,
                "LgCh", "LargeChange", 10.0f, 0.0f, 10000.0f, 1.0f, 1, true));
            if (safeTag == "Slider") {
                pStack.AddChild(this.MakeXamlScrubberRow(elemId, "Tick Step", "TickFrequency", "T", 1.0f, 0.0f, 10000.0f, 0.5f, 2, true));
                pStack.AddChild(this.MakeCompactBoolRow(elemId, "Snap Ticks", "IsSnapToTickEnabled",
                    this.FindStagedXamlPropVal("IsSnapToTickEnabled", "False"),
                    this.FindStagedXamlPropSource("IsSnapToTickEnabled"),
                    this.IsXamlPropMixed("IsSnapToTickEnabled")));
            }
        } else if (safeTag == "ItemsControl" || safeTag == "ListBox" || safeTag == "ListView" ||
                   safeTag == "ComboBox" || safeTag == "TabControl") {
            secTitle = this.LocText("XamlCatItems", "Items & Selection");
            pStack.AddChild(this.MakeBlendPropRow(elemId, "ItemsSource", this.FindStagedXamlPropVal("ItemsSource", ""), this.FindStagedXamlPropSource("ItemsSource")));
            if (safeTag != "ItemsControl") {
                pStack.AddChild(this.MakeXamlScrubberRow(elemId, "Sel Index", "SelectedIndex", "#", -1.0f, -1.0f, 10000.0f, 1.0f, 0, true));
                pStack.AddChild(this.MakeBlendPropRow(elemId, "SelectedItem", this.FindStagedXamlPropVal("SelectedItem", ""), this.FindStagedXamlPropSource("SelectedItem")));
            }
            pStack.AddChild(this.MakeBlendPropRow(elemId, "DisplayMemberPath", this.FindStagedXamlPropVal("DisplayMemberPath", ""), this.FindStagedXamlPropSource("DisplayMemberPath")));
            if (safeTag != "ItemsControl") {
                pStack.AddChild(this.MakeBlendPropRow(elemId, "SelectedValuePath", this.FindStagedXamlPropVal("SelectedValuePath", ""), this.FindStagedXamlPropSource("SelectedValuePath")));
            }
            if (safeTag == "ListBox" || safeTag == "ListView") {
                pStack.AddChild(this.MakeDropdownEnumRow(elemId, "SelectionMode", "Single,Multiple,Extended",
                    this.FindStagedXamlPropVal("SelectionMode", "Single"),
                    this.FindStagedXamlPropSource("SelectionMode"),
                    this.IsXamlPropMixed("SelectionMode")));
            } else if (safeTag == "ComboBox") {
                pStack.AddChild(this.MakeCompactBoolRow(elemId, "IsEditable", "IsEditable",
                    this.FindStagedXamlPropVal("IsEditable", "False"),
                    this.FindStagedXamlPropSource("IsEditable"),
                    this.IsXamlPropMixed("IsEditable")));
                pStack.AddChild(this.MakeBlendPropRow(elemId, "Text", this.FindStagedXamlPropVal("Text", ""), this.FindStagedXamlPropSource("Text")));
                pStack.AddChild(this.MakeBlendPropRow(elemId, "PlaceholderText", this.FindStagedXamlPropVal("PlaceholderText", ""), this.FindStagedXamlPropSource("PlaceholderText")));
            } else if (safeTag == "TabControl") {
                pStack.AddChild(this.MakeDropdownEnumRow(elemId, "TabStripPlacement", "Top,Bottom,Left,Right",
                    this.FindStagedXamlPropVal("TabStripPlacement", "Top"),
                    this.FindStagedXamlPropSource("TabStripPlacement"),
                    this.IsXamlPropMixed("TabStripPlacement")));
            }
            pStack.AddChild(this.MakeFontSizePresetRow(elemId));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "FontWeight", "Light,Normal,Medium,SemiBold,Bold",
                this.FindStagedXamlPropVal("FontWeight", "Normal"),
                this.FindStagedXamlPropSource("FontWeight"),
                this.IsXamlPropMixed("FontWeight")));
        } else if (this.IsShapeXamlTag(safeTag)) {
            secTitle = this.LocText("XamlCatShape", "Geometry & Stroke");
            if (safeTag == "Path") {
                pStack.AddChild(this.MakeBlendPropRow(elemId, "Data", this.FindStagedXamlPropVal("Data", ""), this.FindStagedXamlPropSource("Data")));
            } else if (safeTag == "Rectangle") {
                pStack.AddChild(this.MakeDualScrubberRow(elemId,
                    "RadX", "RadiusX", 0.0f, 0.0f, 512.0f, 1.0f, 1,
                    "RadY", "RadiusY", 0.0f, 0.0f, 512.0f, 1.0f, 1, true));
            } else if (safeTag == "Line") {
                pStack.AddChild(this.MakeDualScrubberRow(elemId,
                    "X1", "X1", 0.0f, -8192.0f, 8192.0f, 1.0f, 1,
                    "Y1", "Y1", 0.0f, -8192.0f, 8192.0f, 1.0f, 1, false));
                pStack.AddChild(this.MakeDualScrubberRow(elemId,
                    "X2", "X2", 100.0f, -8192.0f, 8192.0f, 1.0f, 1,
                    "Y2", "Y2", 0.0f, -8192.0f, 8192.0f, 1.0f, 1, false));
            } else if (safeTag == "Polygon" || safeTag == "Polyline") {
                pStack.AddChild(this.MakeBlendPropRow(elemId, "Points", this.FindStagedXamlPropVal("Points", ""), this.FindStagedXamlPropSource("Points")));
            }
            if (safeTag != "Line") {
                pStack.AddChild(this.MakeDropdownEnumRow(elemId, "Stretch", "None,Fill,Uniform,UniformToFill",
                    this.FindStagedXamlPropVal("Stretch", safeTag == "Path" ? "None" : "Fill"),
                    this.FindStagedXamlPropSource("Stretch"),
                    this.IsXamlPropMixed("Stretch")));
            }
            pStack.AddChild(this.MakeXamlScrubberRow(elemId, "Stroke W", "StrokeThickness", "S", 1.0f, 0.0f, 128.0f, 0.5f, 1, true));
            pStack.AddChild(this.MakeBlendPropRow(elemId, "StrokeDashArray", this.FindStagedXamlPropVal("StrokeDashArray", ""), this.FindStagedXamlPropSource("StrokeDashArray")));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "StrokeStartLineCap", "Flat,Round,Square,Triangle",
                this.FindStagedXamlPropVal("StrokeStartLineCap", "Flat"),
                this.FindStagedXamlPropSource("StrokeStartLineCap"),
                this.IsXamlPropMixed("StrokeStartLineCap")));
            if (safeTag == "Path") {
                pStack.AddChild(this.MakeDualScrubberRow(elemId,
                    "Trm0", "TrimStart", 0.0f, 0.0f, 1.0f, 0.01f, 2,
                    "Trm1", "TrimEnd", 1.0f, 0.0f, 1.0f, 0.01f, 2, true));
            }
        } else if (safeTag == "BoxShadow") {
            secTitle = "Box Shadow";
            pStack.AddChild(this.MakeBrushSchemaRow(elemId, "Color", this.FindStagedXamlPropVal("Color", "#7F000000"), this.FindStagedXamlPropSource("Color")));
            pStack.AddChild(this.MakeXamlScrubberRow(elemId, "BlurRadius", "BlurRadius", "B", 10.0f, 0.0f, 256.0f, 1.0f, 1, true));
            pStack.AddChild(this.MakeDualScrubberRow(elemId,
                "OffX", "OffsetX", 0.0f, -256.0f, 256.0f, 1.0f, 1,
                "OffY", "OffsetY", 4.0f, -256.0f, 256.0f, 1.0f, 1, true));
            pStack.AddChild(this.MakeDualScrubberRow(elemId,
                "Sprd", "Spread", 0.0f, -128.0f, 128.0f, 0.5f, 1,
                "ShOp", "ShadowOpacity", 1.0f, 0.0f, 1.0f, 0.02f, 2, true));
            pStack.AddChild(this.MakeCompactBoolRow(elemId, "Inside", "Inside",
                this.FindStagedXamlPropVal("Inside", "False"),
                this.FindStagedXamlPropSource("Inside"),
                this.IsXamlPropMixed("Inside")));
        } else if (safeTag == "MotionView") {
            secTitle = this.LocText("CardMotionSource", "Motion Source");
            pStack.AddChild(this.MakeBlendPropRow(elemId, "Source", this.FindStagedXamlPropVal("Source", ""), this.FindStagedXamlPropSource("Source")));
            pStack.AddChild(this.MakeBlendPropRow(elemId, "StateMachine", this.FindStagedXamlPropVal("StateMachine", ""), this.FindStagedXamlPropSource("StateMachine")));
            pStack.AddChild(this.MakeBlendPropRow(elemId, "Artboard", this.FindStagedXamlPropVal("Artboard", ""), this.FindStagedXamlPropSource("Artboard")));
            pStack.AddChild(this.MakeXamlScrubberRow(elemId, "Speed", "Speed", "S", 1.0f, 0.0f, 10.0f, 0.1f, 2, true));
            pStack.AddChild(this.MakeCompactBoolRow(elemId, "IsPaused", "IsPaused",
                this.FindStagedXamlPropVal("IsPaused", "False"),
                this.FindStagedXamlPropSource("IsPaused"),
                this.IsXamlPropMixed("IsPaused")));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "Stretch", "None,Fill,Uniform,UniformToFill",
                this.FindStagedXamlPropVal("Stretch", "Uniform"),
                this.FindStagedXamlPropSource("Stretch"),
                this.IsXamlPropMixed("Stretch")));
        } else if (!this.IsContainerOnlyXamlTag(safeTag)) {
            secTitle = this.LocText("XamlCatContent", "Content & Interaction");
            if (this.FindStagedXamlPropSource("Content") != 0) {
                pStack.AddChild(this.MakeBlendPropRow(elemId, "Content", this.FindStagedXamlPropVal("Content", ""), this.FindStagedXamlPropSource("Content")));
            }
            pStack.AddChild(this.MakeFontSizePresetRow(elemId));
            pStack.AddChild(this.MakeDropdownEnumRow(elemId, "FontWeight", "Light,Normal,Medium,SemiBold,Bold",
                this.FindStagedXamlPropVal("FontWeight", "Normal"),
                this.FindStagedXamlPropSource("FontWeight"),
                this.IsXamlPropMixed("FontWeight")));
        }

        if (secTitle.Length > 0 && pStack.ChildCount() > 0) {
            this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle(secTitle));
            var pCard = this.MakeCtxCardBorder();
            pCard.Child = pStack;
            this._xamlPropsPanel.AddChild(pCard);
        }
    }

    public void AppendXamlDesignDataInspectorCard(string safeTag, int elemId, int line1) {
        var self = this;
        int capId = elemId;
        int fieldCount = (this._xamlDesignDataKeys != null) ? this._xamlDesignDataKeys.Length : 0;
        bool autoExpand = this._xamlDesignDataHasOverrides || this.SelectedXamlHasDataBinding();
        bool effectiveExpanded = this._xamlDesignDataUserToggled ? this._xamlDesignDataCardExpanded : autoExpand;

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("*,Auto");
        hdrRow.ColumnSpacing = 4.0f;
        hdrRow.Margin = new Thickness(0.0f, 2.0f, 0.0f, 0.0f);

        string hdrTitle = this.LocText("XamlCatDesignData", "Design Data") + " (" + EditorMath.IntToStr(fieldCount) + ")";
        var btnExp = this.MakeTinyButton("", hdrTitle, "Theme.BgHeader", "Theme.TextSecondary", "");
        btnExp.Height = 24.0f;
        btnExp.FontSize = 11.5f;
        btnExp.HorizontalAlignment = HorizontalAlignment.Stretch;
        btnExp.HorizontalContentAlignment = HorizontalAlignment.Left;
        this.MarkButtonLocalChrome(btnExp);
        this.SetExpanderButtonContent(
            btnExp,
            effectiveExpanded,
            hdrTitle,
            this._xamlSampleDataOn ? "Theme.AccentHover" : "Theme.TextSecondary");
        btnExp.Click += (object s, RoutedEventArgs e) => {
            self._xamlDesignDataUserToggled = true;
            self._xamlDesignDataCardExpanded = !effectiveExpanded;
            self.RebuildBlendXamlInspector(safeTag, capId, line1);
        };
        UIElement.SetGridColumn(btnExp, 0);

        var actStrip = new StackPanel();
        actStrip.Orientation = Orientation.Horizontal;
        actStrip.Spacing = 3.0f;
        actStrip.VerticalAlignment = VerticalAlignment.Center;

        string capSampleScope = this._xamlDesignDataScope;
        var btnResetOv = this.MakeIconButton(
            "refresh",
            this.BpLoc("TipResetPreviewSampleData", "Reset preview values to saved dataset or preset. No files change.",
                "将预览值恢复为已保存的数据或预设，不修改文件。"),
            "Theme.BgInput",
            "Theme.Warning",
            "");
        btnResetOv.Width = 22.0f;
        btnResetOv.Height = 22.0f;
        this.MarkButtonLocalChrome(btnResetOv);
        btnResetOv.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("xaml_reset_sample_data_overrides", self.EncodePayloadPair("extra.sampleScope", capSampleScope));
        };
        actStrip.AddChild(btnResetOv);

        bool isOn = this._xamlSampleDataOn;
        var btnOnOff = this.MakeTinyButton(
            isOn ? "ON" : "OFF",
            this.LocText("TipToggleDesignData", "Toggle Design-Time Sample Data Overlay on Artboard"),
            isOn ? "Theme.Accent" : "Theme.BgInput",
            isOn ? "Theme.TextOnAccent" : "Theme.TextMuted",
            "");
        btnOnOff.Height = 22.0f;
        btnOnOff.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this.MarkButtonLocalChrome(btnOnOff);
        btnOnOff.Click += (object s, RoutedEventArgs e) => {
            string nextFlag = self._xamlSampleDataOn ? "0" : "1";
            self.DispatchCommand("xaml_toggle_sample_data", self.EncodePayloadPair("extra.enabled", nextFlag));
        };
        actStrip.AddChild(btnOnOff);

        var btnOpenJson = this.MakeTinyButton(
            this.LocText("BtnOpenSampleJson", "JSON ↗"),
            this.BpLoc("TipEditDesignDataJson", "Edit sample dataset JSON. Use Save to keep changes.", "编辑示例数据 JSON，使用保存持久化修改。"),
            "Theme.BgInput",
            "Theme.Info",
            "xaml_open_sample_data_json");
        btnOpenJson.Height = 22.0f;
        btnOpenJson.Padding = new Thickness(6.0f, 0.0f, 6.0f, 0.0f);
        this.MarkButtonLocalChrome(btnOpenJson);
        actStrip.AddChild(btnOpenJson);
        var btnDataPanel = this.MakeTinyButton(this.LocText("DataPanelTitle", "Data Panel"),
            "Edit a typed design-time dataset without code", "Theme.BgInput", "Theme.AccentHover", "");
        btnDataPanel.Height = 22.0f;
        btnDataPanel.Click += (object s, RoutedEventArgs e) => { self.OpenXamlDataPanel(); };
        actStrip.AddChild(btnDataPanel);

        UIElement.SetGridColumn(actStrip, 1);
        hdrRow.AddChild(btnExp);
        hdrRow.AddChild(actStrip);
        this._xamlPropsPanel.AddChild(hdrRow);

        if (!effectiveExpanded) {
            return;
        }

        var card = this.MakeCtxCardBorder();
        var stack = new StackPanel();
        stack.Orientation = Orientation.Vertical;
        stack.Spacing = 4.0f;

        var previewOnly = new TextBlock(this.BpLoc("LblPreviewOnlySampleValues",
            "These values change the preview only. Edit JSON to keep changes.",
            "下方数值仅修改预览。要保留改动，请编辑 JSON。"));
        previewOnly.FontSize = 10.5f;
        previewOnly.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(previewOnly, "Theme.TextMuted");
        stack.AddChild(previewOnly);

        // 1. 4-Preset Segmented Bar (Default | Empty | Legendary | LocLong)
        var presetCapsule = new Border();
        presetCapsule.CornerRadius = new CornerRadius(4.0f);
        presetCapsule.Padding = new Thickness(2.0f);
        this.BindThemeBackground(presetCapsule, "Theme.BgDeep");
        var presetGrid = new Grid();
        presetGrid.SetColumnDefinitions("*,*,*,*");
        presetGrid.ColumnSpacing = 2.0f;

        string[] pIds = new string[4];
        pIds[0] = "Default"; pIds[1] = "Empty"; pIds[2] = "Legendary"; pIds[3] = "LocalizationLong";
        string[] pShort = new string[4];
        pShort[0] = this.LocText("PresetDesignDefault", "Default");
        pShort[1] = this.LocText("PresetEmpty", "Empty");
        pShort[2] = this.LocText("PresetLegendary", "Legendary");
        pShort[3] = "LocLong";
        string curPreset = (this._activeDesignDataPresetUi != null && this._activeDesignDataPresetUi.Length > 0)
            ? this._activeDesignDataPresetUi
            : "Default";

        for (int pi = 0; pi < 4; pi += 1) {
            string capPresetId = pIds[pi];
            bool activeP = (curPreset == capPresetId);
            var pBtn = this.MakeTinyButton(
                pShort[pi],
                capPresetId,
                activeP ? "Theme.BgToggleActive" : "Theme.Transparent",
                activeP ? "Theme.AccentHover" : "Theme.TextSecondary",
                "");
            pBtn.Height = 21.0f;
            pBtn.FontSize = 10.5f;
            pBtn.Padding = new Thickness(2.0f, 0.0f, 2.0f, 0.0f);
            pBtn.BorderThickness = new Thickness(0.0f);
            this.BindThemeBorder(pBtn, "Theme.Transparent");
            this.MarkButtonLocalChrome(pBtn);
            pBtn.Click += (object s, RoutedEventArgs e) => {
                string encP = self.EncodePayloadPair("textPayload", capPresetId) +
                              self.EncodePayloadPair("extra.preset", capPresetId);
                self.DispatchCommand("set_design_data_preset", encP);
            };
            UIElement.SetGridColumn(pBtn, pi);
            presetGrid.AddChild(pBtn);
        }
        presetCapsule.Child = presetGrid;
        stack.AddChild(presetCapsule);

        // 2. Type-Aware Live Telemetry Field Rows
        if (fieldCount == 0) {
            var emptyTb = new TextBlock(this.LocText("LblDesignDataEmpty", "No bindings or ViewModel fields yet — add a mock key below."));
            emptyTb.FontSize = 11.0f;
            emptyTb.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            stack.AddChild(emptyTb);
        } else {
            for (int fi = 0; fi < fieldCount; fi += 1) {
                string fKey = this._xamlDesignDataKeys[fi];
                string fKind = this._xamlDesignDataKinds[fi];
                string fVal = this._xamlDesignDataVals[fi];
                bool fBound = this._xamlDesignDataBound[fi];
                stack.AddChild(this.BuildSingleDesignDataFieldRow(fKey, fKind, fVal, fBound));
            }
        }

        // 3. Quick Add Mock Field Row
        var sep = new Border();
        sep.Height = 1.0f;
        sep.Margin = new Thickness(0.0f, 2.0f, 0.0f, 2.0f);
        this.BindThemeBackground(sep, "Theme.BorderSubtle");
        stack.AddChild(sep);

        var addRow = new Grid();
        addRow.SetColumnDefinitions("*,*,24");
        addRow.ColumnSpacing = 3.0f;
        TextBox addKeyBox = this.MakeCompactXamlTextBox("", this.LocText("HintSampleKey", "Mock Key"), 11.0f);
        TextBox addValBox = this.MakeCompactXamlTextBox("", this.LocText("HintSampleVal", "Sample Value"), 11.0f);
        var btnAdd = this.MakeIconButton("add", this.BpLoc("TipAddPreviewSampleValue", "Add or override a preview-only value", "添加或覆盖仅用于预览的值"), "Theme.AccentSubtle", "Theme.AccentHover", "");
        btnAdd.Width = 24.0f;
        btnAdd.Height = 24.0f;
        this.MarkButtonLocalChrome(btnAdd);
        btnAdd.Click += (object s, RoutedEventArgs e) => {
            string nk = addKeyBox.Text == null ? "" : addKeyBox.Text.Trim();
            string nv = addValBox.Text == null ? "" : addValBox.Text.Trim();
            if (nk.Length == 0) { return; }
            string encAdd = self.EncodePayloadPair("extra.sampleScope", capSampleScope) + self.EncodePayloadPair("propPath", nk) +
                            self.EncodePayloadPair("textPayload", nv) +
                            self.EncodePayloadPair("extra.editPhase", "3");
            self.DispatchCommand("xaml_set_sample_data_field", encAdd);
        };
        UIElement.SetGridColumn(addKeyBox, 0);
        UIElement.SetGridColumn(addValBox, 1);
        UIElement.SetGridColumn(btnAdd, 2);
        addRow.AddChild(addKeyBox);
        addRow.AddChild(addValBox);
        addRow.AddChild(btnAdd);
        stack.AddChild(addRow);

        card.Child = stack;
        this._xamlPropsPanel.AddChild(card);
    }

    public Grid BuildSingleDesignDataFieldRow(string key, string kind, string val, bool isBound) {
        var self = this;
        string capSampleScope = this._xamlDesignDataScope;
        string capKey = key == null ? "" : key;
        string capKind = kind == null ? "string" : kind;
        string curVal = val == null ? "" : val;

        var row = new Grid();
        row.SetColumnDefinitions("88,*");
        row.ColumnSpacing = 4.0f;

        var lblWrap = new StackPanel();
        lblWrap.Orientation = Orientation.Horizontal;
        lblWrap.Spacing = 3.0f;
        lblWrap.VerticalAlignment = VerticalAlignment.Center;
        if (isBound) {
            var bTag = new TextBlock("{B}");
            bTag.FontSize = 9.5f;
            bTag.FontWeight = "Bold";
            bTag.VerticalAlignment = VerticalAlignment.Center;
            this.BindThemeForeground(bTag, "Theme.AccentHover");
            lblWrap.AddChild(bTag);
        }
        var keyLbl = new TextBlock(capKey);
        keyLbl.FontSize = 11.5f;
        keyLbl.FontWeight = isBound ? "SemiBold" : "Normal";
        keyLbl.TextTrimming = TextTrimming.CharacterEllipsis;
        keyLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(keyLbl, isBound ? "Theme.TextPrimary" : "Theme.TextSecondary");
        lblWrap.SetToolTip(capKey + " (" + capKind + ")" + (isBound ? " — Bound in XAML" : ""));
        lblWrap.AddChild(keyLbl);
        UIElement.SetGridColumn(lblWrap, 0);
        row.AddChild(lblWrap);

        if (capKind == "float" || capKind == "int") {
            bool isInt = (capKind == "int");
            float numVal = ParseUtil.ParseFloat(curVal, 0.0f);
            bool isUnitRatio = !isInt && (capKey.Contains("Opacity") || capKey.Contains("Ratio") ||
                (numVal >= 0.0f && numVal <= 1.0f && curVal.Contains(".")));
            int dec = isInt ? 0 : (isUnitRatio ? 2 : 1);
            var sc = new NumericScrubber();
            sc.Height = 23.0f;
            sc.Label = isInt ? "#" : "~";
            sc.Minimum = isUnitRatio ? 0.0f : -9999.0f;
            sc.Maximum = isUnitRatio ? 1.0f : 99999.0f;
            sc.Step = isInt ? 1.0f : (isUnitRatio ? 0.02f : 1.0f);
            sc.Decimals = dec;
            sc.Value = numVal;
            int capDec = dec;
            sc.ValueChanged += (object s, ValueEditLifecycleEventArgs ev) => {
                if (ev.Phase == EditLifecyclePhase.Change) {
                    string vStr = self.FormatScrubberAttrValue(ev.NewValue, capDec);
                    string enc = self.EncodePayloadPair("extra.sampleScope", capSampleScope) + self.EncodePayloadPair("propPath", capKey) +
                                 self.EncodePayloadPair("textPayload", vStr) +
                                 self.EncodePayloadPair("extra.editPhase", "1");
                    self.DispatchCommand("xaml_set_sample_data_field", enc);
                }
            };
            sc.EditCommitted += (object s, ValueEditLifecycleEventArgs ev) => {
                string vStr = self.FormatScrubberAttrValue(ev.NewValue, capDec);
                string enc = self.EncodePayloadPair("extra.sampleScope", capSampleScope) + self.EncodePayloadPair("propPath", capKey) +
                             self.EncodePayloadPair("textPayload", vStr) +
                             self.EncodePayloadPair("extra.editPhase", "2");
                self.DispatchCommand("xaml_set_sample_data_field", enc);
            };
            UIElement.SetGridColumn(sc, 1);
            row.AddChild(sc);
            return row;
        }

        if (capKind == "bool") {
            var stateHolder = new bool[1];
            stateHolder[0] = (curVal == "True" || curVal == "true" || curVal == "1");
            var boolBtn = this.MakeTinyButton(
                stateHolder[0] ? "True" : "False",
                "Toggle boolean sample value for " + capKey,
                stateHolder[0] ? "Theme.AccentSubtle" : "Theme.BgInput",
                stateHolder[0] ? "Theme.AccentHover" : "Theme.TextMuted",
                "");
            boolBtn.Height = 23.0f;
            boolBtn.HorizontalAlignment = HorizontalAlignment.Stretch;
            this.MarkButtonLocalChrome(boolBtn);
            boolBtn.Click += (object s, RoutedEventArgs e) => {
                stateHolder[0] = !stateHolder[0];
                string nextB = stateHolder[0] ? "True" : "False";
                boolBtn.SetContent(nextB);
                self.BindThemeBackground(boolBtn, stateHolder[0] ? "Theme.AccentSubtle" : "Theme.BgInput");
                self.BindThemeForeground(boolBtn, stateHolder[0] ? "Theme.AccentHover" : "Theme.TextMuted");
                string enc = self.EncodePayloadPair("extra.sampleScope", capSampleScope) + self.EncodePayloadPair("propPath", capKey) +
                             self.EncodePayloadPair("textPayload", nextB) +
                             self.EncodePayloadPair("extra.editPhase", "2");
                self.DispatchCommand("xaml_set_sample_data_field", enc);
            };
            UIElement.SetGridColumn(boolBtn, 1);
            row.AddChild(boolBtn);
            return row;
        }

        if (capKind == "color") {
            var colGrid = new Grid();
            colGrid.SetColumnDefinitions("20,*");
            colGrid.ColumnSpacing = 4.0f;
            var swatch = new Border();
            swatch.Width = 20.0f;
            swatch.Height = 20.0f;
            swatch.CornerRadius = new CornerRadius(3.0f);
            swatch.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(swatch, "Theme.Border");
            swatch.Background = new SolidColorBrush(curVal.StartsWith("#") ? curVal : "#FF38BDF8");
            UIElement.SetGridColumn(swatch, 0);

            TextBox hexBox = this.MakeCompactXamlTextBox(curVal, "#FFRRGGBB", 11.5f);
            var lastHex = new string[1];
            lastHex[0] = curVal;
            hexBox.KeyDown += (object s, KeyEventArgs ke) => {
                if (ke.Key == KeyCode.Enter) {
                    string nh = hexBox.Text == null ? "" : hexBox.Text.Trim();
                    if (nh.Length > 0 && nh != lastHex[0]) {
                        lastHex[0] = nh;
                        if (nh.StartsWith("#")) { swatch.Background = new SolidColorBrush(nh); }
                        string enc = self.EncodePayloadPair("extra.sampleScope", capSampleScope) + self.EncodePayloadPair("propPath", capKey) +
                                     self.EncodePayloadPair("textPayload", nh) +
                                     self.EncodePayloadPair("extra.editPhase", "2");
                        self.DispatchCommand("xaml_set_sample_data_field", enc);
                    }
                    ke.Handled = true;
                }
            };
            hexBox.LostFocus += (object s, RoutedEventArgs re) => {
                string nh = hexBox.Text == null ? "" : hexBox.Text.Trim();
                if (nh.Length > 0 && nh != lastHex[0]) {
                    lastHex[0] = nh;
                    if (nh.StartsWith("#")) { swatch.Background = new SolidColorBrush(nh); }
                    string enc = self.EncodePayloadPair("extra.sampleScope", capSampleScope) + self.EncodePayloadPair("propPath", capKey) +
                                 self.EncodePayloadPair("textPayload", nh) +
                                 self.EncodePayloadPair("extra.editPhase", "2");
                    self.DispatchCommand("xaml_set_sample_data_field", enc);
                }
            };
            UIElement.SetGridColumn(hexBox, 1);
            colGrid.AddChild(swatch);
            colGrid.AddChild(hexBox);
            UIElement.SetGridColumn(colGrid, 1);
            row.AddChild(colGrid);
            return row;
        }

        TextBox strBox = this.MakeCompactXamlTextBox(curVal, this.LocText("HintSampleVal", "Sample Value"), 11.5f);
        var lastStr = new string[1];
        lastStr[0] = curVal;
        strBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter) {
                string ns = strBox.Text == null ? "" : strBox.Text;
                if (ns != lastStr[0]) {
                    lastStr[0] = ns;
                    string enc = self.EncodePayloadPair("extra.sampleScope", capSampleScope) + self.EncodePayloadPair("propPath", capKey) +
                                 self.EncodePayloadPair("textPayload", ns) +
                                 self.EncodePayloadPair("extra.editPhase", "2");
                    self.DispatchCommand("xaml_set_sample_data_field", enc);
                }
                ke.Handled = true;
            }
        };
        strBox.LostFocus += (object s, RoutedEventArgs re) => {
            string ns = strBox.Text == null ? "" : strBox.Text;
            if (ns != lastStr[0]) {
                lastStr[0] = ns;
                string enc = self.EncodePayloadPair("extra.sampleScope", capSampleScope) + self.EncodePayloadPair("propPath", capKey) +
                             self.EncodePayloadPair("textPayload", ns) +
                             self.EncodePayloadPair("extra.editPhase", "2");
                self.DispatchCommand("xaml_set_sample_data_field", enc);
            }
        };
        UIElement.SetGridColumn(strBox, 1);
        row.AddChild(strBox);
        return row;
    }
}
