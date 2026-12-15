module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    public ScrollViewer AssetInspectorHost;
    public Image AssetPreviewImage;
    public Image TexturePreviewImage;
    public CustomDrawElement TextureSliceOverlayCanvas;
    public CustomDrawElement AudioWaveformCanvas;
    public Image GltfPreviewImage;

    public StackPanel _assetInspBody;
    public Border _assetInspHeader;
    public TextBlock _assetInspPathText;
    public TextBlock _assetInspKindBadge;
    public Button _btnAssetInspBack;

    public StackPanel _matInspPanel;
    public StackPanel _texInspPanel;
    public StackPanel _audioInspPanel;
    public StackPanel _gltfInspPanel;

    public bool _suppressAssetInspEvents = false;
    public string _inspectedAssetKindUi = "None";
    public string _inspectedAssetPathUi = "";
    public string _inspectorBackTargetLabel = "";

    // Material inspector controls & state
    public Button _btnMatShapeSphere;
    public Button _btnMatShapeCube;
    public Button _btnMatShapePlane;
    public TextBox _matNameBox;
    public Border _matAlbedoSwatch;
    public Slider _matAlbedoR;
    public Slider _matAlbedoG;
    public Slider _matAlbedoB;
    public Slider _matMetallicSlider;
    public Slider _matRoughnessSlider;
    public Slider _matEmissiveR;
    public Slider _matEmissiveG;
    public Slider _matEmissiveB;
    public Button _btnMatDoubleSided;
    public Button _btnMatAlphaBlend;
    public Button _btnMatUnlit;
    public Button _btnMatOpenGraph;
    public Button _btnMatSave;
    public StackPanel _matShaderParamsPanel;
    public string[] _matSlotNames;
    public TextBlock[] _matSlotValueTexts;
    public bool _matDoubleSidedVal = false;
    public bool _matAlphaBlendVal = false;
    public bool _matUnlitVal = false;
    public float _matAlbR = 0.85f;
    public float _matAlbG = 0.88f;
    public float _matAlbB = 0.92f;
    public float _matAlbA = 1.0f;
    public float _matEmR = 0.0f;
    public float _matEmG = 0.0f;
    public float _matEmB = 0.0f;
    public bool _previewOrbitDragging = false;
    public float _previewOrbitLastX = 0.0f;
    public float _previewOrbitLastY = 0.0f;

    // Texture & SpriteSheetSlicer controls & state
    public TextBlock _texMetaText;
    public Button _btnTexFilterLinear;
    public Button _btnTexFilterNearest;
    public Button _btnTexWrapRepeat;
    public Button _btnTexWrapClamp;
    public Button _btnTexSrgb;
    public TextBox _texPpuBox;
    public TextBox _texColsBox;
    public TextBox _texRowsBox;
    public TextBox _texPadBox;
    public TextBox _texMarginBox;
    public Button _btnTexSliceGrid;
    public TextBox _texNineLBox;
    public TextBox _texNineRBox;
    public TextBox _texNineTBox;
    public TextBox _texNineBBox;
    public Button _btnTexSliceNine;
    public TextBlock _texSliceSummaryText;
    public Button _btnTexSaveImport;
    public TextBox _texToMotionPrefixBox;
    public TextBox _texToMotionClipBox;
    public TextBox _texToMotionFpsBox;
    public Button _btnTexToMotion;
    public bool _texSrgbVal = true;
    public int _texWVal = 0;
    public int _texHVal = 0;
    public float[] _texSliceU0;
    public float[] _texSliceV0;
    public float[] _texSliceU1;
    public float[] _texSliceV1;
    public float[] _texSlicePivX;
    public float[] _texSlicePivY;
    public string[] _texSliceNames;
    public int _texSelectedSliceIdx = -1;
    public int TextureSliceOverlayDrawCount = 0;

    // Extended Slicer & Selected-Slice Inspector controls
    public TextBox _texAlphaThreshBox;
    public Button _btnTexAutoSlice;
    public Button _btnTexAddSlice;
    public Button _btnTexClearSlices;
    public TextBox _texCellWBox;
    public TextBox _texCellHBox;
    public Button _btnTexSliceCellSize;
    public Border _texSelSliceCard;
    public TextBlock _texSelHeaderText;
    public Button _btnTexSelPrev;
    public Button _btnTexSelNext;
    public Button _btnTexSelDel;
    public TextBox _texSelNameBox;
    public TextBox _texSelXBox;
    public TextBox _texSelYBox;
    public TextBox _texSelWBox;
    public TextBox _texSelHBox;
    public TextBox _texSelPivXBox;
    public TextBox _texSelPivYBox;
    public Button _btnTexPivCenter;
    public Button _btnTexPivBottom;
    public Button _btnTexPivApplyAll;
    public string _texSelNameVal = "";
    public int _texSelPxXVal = 0;
    public int _texSelPxYVal = 0;
    public int _texSelPxWVal = 0;
    public int _texSelPxHVal = 0;
    public float _texSelPivXVal = 0.5f;
    public float _texSelPivYVal = 0.5f;

    // Audio waveform controls & state
    public TextBlock _audioMetaText;
    public Button _btnAudioPlay;
    public Button _btnAudioStop;
    public float[] _audioPeaks;
    public float _audioScrubNorm = 0.0f;
    public bool _audioPlayingUi = false;
    public bool _audioWaveformScrubbing = false;
    public int AudioWaveformDrawCount = 0;

    // glTF 3D stats & preview controls
    public TextBlock _gltfStatsText;
    public TextBlock _gltfBoundsText;
    public TextBlock _gltfMeshNamesText;
    public TextBlock _gltfJointsText;
    public TextBlock _gltfAnimHdrText;
    public WrapPanel _gltfClipsWrap;
    public Button _btnGltfPlayClip;
    public TextBlock _gltfScaleLbl;
    public TextBox _gltfScaleBox;
    public Button _btnGltfSaveImport;
    public Button _btnGltfInstantiate;
    public int _gltfMeshCountUi = 0;
    public int _gltfNodeCountUi = 0;
    public int _gltfMatCountUi = 0;
    public int _gltfTexCountUi = 0;
    public int _gltfVertCountUi = 0;
    public int _gltfTriCountUi = 0;
    public string _gltfBoundsStrUi = "";
    public string _gltfMeshNamesCsvUi = "";
    public string _gltfAnimNamesCsvUi = "";
    public string _gltfJointNamesCsvUi = "";
    public string _gltfActiveClipUi = "";
    public bool _gltfPlayingUi = false;
    public float _gltfImportScaleUi = 1.0f;
    public bool _gltfHasExtendedUi = false;

    private ScrollViewer BuildAssetInspectorHost() {
        var self = this;
        this._suppressAssetInspEvents = false;
        this._inspectedAssetKindUi = "None";
        this._inspectedAssetPathUi = "";
        this._inspectorBackTargetLabel = "";
        this._matAlbR = 0.85f;
        this._matAlbG = 0.88f;
        this._matAlbB = 0.92f;
        this._matAlbA = 1.0f;
        this._texSrgbVal = true;
        this._gltfMeshCountUi = 0;
        this._gltfNodeCountUi = 0;
        this._gltfMatCountUi = 0;
        this._gltfTexCountUi = 0;
        this._gltfVertCountUi = 0;
        this._gltfTriCountUi = 0;
        this._gltfBoundsStrUi = "";
        this._gltfMeshNamesCsvUi = "";
        this._gltfAnimNamesCsvUi = "";
        this._gltfJointNamesCsvUi = "";
        this._gltfActiveClipUi = "";
        this._gltfPlayingUi = false;
        this._gltfImportScaleUi = 1.0f;
        this._gltfHasExtendedUi = false;
        this._materialSlotPaths = new string[0];
        this._materialSlotElements = new UIElement[0];
        this._materialSlotFilters = new string[0];
        this._matSlotNames = new string[0];
        this._matSlotValueTexts = new TextBlock[0];
        this._texSliceU0 = new float[0];
        this._texSliceV0 = new float[0];
        this._texSliceU1 = new float[0];
        this._texSliceV1 = new float[0];
        this._texSlicePivX = new float[0];
        this._texSlicePivY = new float[0];
        this._texSliceNames = new string[0];
        this._texSelectedSliceIdx = -1;
        this._audioPeaks = new float[0];

        this.AssetInspectorHost = new ScrollViewer();
        this.AssetInspectorHost.HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled;
        this.AssetInspectorHost.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        this.AssetInspectorHost.Visibility = Visibility.Collapsed;

        this._assetInspBody = new StackPanel();
        this._assetInspBody.Orientation = Orientation.Vertical;
        this._assetInspBody.Spacing = 6.0f;
        this._assetInspBody.Margin = new Thickness(6.0f);

        // Shared Header
        this._assetInspHeader = new Border();
        this.BindThemeBackground(this._assetInspHeader, "Theme.BgHeader");
        this.BindThemeBorder(this._assetInspHeader, "Theme.Border");
        this._assetInspHeader.BorderThickness = new Thickness(1.0f);
        this._assetInspHeader.CornerRadius = new CornerRadius(4.0f);
        this._assetInspHeader.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);

        var hdrRow = new Grid();
        hdrRow.SetColumnDefinitions("Auto,Auto,*");
        hdrRow.ColumnSpacing = 6.0f;

        this._assetInspKindBadge = new TextBlock("Asset");
        this._assetInspKindBadge.FontSize = 10.5f;
        this._assetInspKindBadge.FontWeight = "Bold";
        this.BindThemeForeground(this._assetInspKindBadge, "Theme.AccentHover");
        this._assetInspKindBadge.VerticalAlignment = VerticalAlignment.Center;

        this._assetInspPathText = new TextBlock("");
        this._assetInspPathText.FontSize = 11.0f;
        this._assetInspPathText.MinWidth = 0.0f;
        this._assetInspPathText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._assetInspPathText, "Theme.TextPrimary");
        this._assetInspPathText.VerticalAlignment = VerticalAlignment.Center;

        this._btnAssetInspBack = this.MakeInspectorActionButton("chevron_left", 
            this.GetInspectorBackButtonLabel(),
            this.LocText("TipBackToEntity", "Switch Inspector Back to Selected Entity"),
            "Theme.BgInput", "Theme.AccentHover", "show_entity_inspector");

        UIElement.SetGridColumn(this._btnAssetInspBack, 0);
        UIElement.SetGridColumn(this._assetInspKindBadge, 1);
        UIElement.SetGridColumn(this._assetInspPathText, 2);
        hdrRow.AddChild(this._btnAssetInspBack);
        hdrRow.AddChild(this._assetInspKindBadge);
        hdrRow.AddChild(this._assetInspPathText);
        this._assetInspHeader.Child = hdrRow;
        this._assetInspBody.AddChild(this._assetInspHeader);

        this.AssetInspectorHost.Content = this._assetInspBody;
        return this.AssetInspectorHost;
    }

    // Keep the shared header/dock entry available at startup. Mount only the
    // requested specialized controls, once, before initial host data binds.
    private void EnsureAssetInspectorPanel(string kind) {
        if (this._assetInspBody == null) { return; }
        if (kind == "Material" && this._matInspPanel == null) {
            this.BuildMaterialInspectorPanel();
            this._assetInspBody.AddChild(this._matInspPanel);
        } else if (kind == "Texture" && this._texInspPanel == null) {
            this.BuildTextureInspectorPanel();
            this._assetInspBody.AddChild(this._texInspPanel);
        } else if (kind == "Audio" && this._audioInspPanel == null) {
            this.BuildAudioInspectorPanel();
            this._assetInspBody.AddChild(this._audioInspPanel);
        } else if (kind == "MeshGltf" && this._gltfInspPanel == null) {
            this.BuildGltfInspectorPanel();
            this._assetInspBody.AddChild(this._gltfInspPanel);
        }
    }

    private Slider MakeUnitSlider(float minV, float maxV, float initV) {
        var sl = new Slider();
        sl.Minimum = minV;
        sl.Maximum = maxV;
        sl.Value = initV;
        sl.MinWidth = 60.0f;
        sl.HorizontalAlignment = HorizontalAlignment.Stretch;
        sl.VerticalAlignment = VerticalAlignment.Center;
        return sl;
    }

    private Grid MakeLabeledSliderRow(string labelText, Slider sl) {
        var row = new Grid();
        row.SetColumnDefinitions("82,*");
        row.ColumnSpacing = 6.0f;
        var lbl = new TextBlock(labelText);
        lbl.FontSize = 10.5f;
        lbl.TextTrimming = TextTrimming.CharacterEllipsis;
        lbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lbl, "Theme.TextSecondary");
        UIElement.SetGridColumn(lbl, 0);
        UIElement.SetGridColumn(sl, 1);
        row.AddChild(lbl);
        row.AddChild(sl);
        return row;
    }

    private void WirePreviewOrbitHandlers(Border box, string orbitCmd) {
        var self = this;
        string cmd = orbitCmd;
        box.PreviewMouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            self._previewOrbitDragging = true;
            self._previewOrbitLastX = e.X;
            self._previewOrbitLastY = e.Y;
            box.CaptureMouse();
            e.Handled = true;
        };
        box.MouseMove += (object s, MouseEventArgs e) => {
            if (!self._previewOrbitDragging) { return; }
            float dx = e.X - self._previewOrbitLastX;
            float dy = e.Y - self._previewOrbitLastY;
            self._previewOrbitLastX = e.X;
            self._previewOrbitLastY = e.Y;
            if (Math.Absf(dx) > 0.25f || Math.Absf(dy) > 0.25f) {
                string enc = self.EncodePayloadPair("pointerX", self.FloatToStr(dx * 0.7f)) +
                             self.EncodePayloadPair("pointerY", self.FloatToStr(-dy * 0.5f));
                self.DispatchCommand(cmd, enc);
            }
        };
        box.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._previewOrbitDragging) {
                self._previewOrbitDragging = false;
                box.ReleaseMouseCapture();
                e.Handled = true;
            }
        };
    }

    private void AddMaterialSlotRow(string slotName, string labelText, string filterExts) {
        var self = this;
        string capSlot = slotName;
        string capFilter = filterExts;

        var slotBox = new Border();
        this.BindThemeBackground(slotBox, "Theme.BgPanel");
        this.BindThemeBorder(slotBox, "Theme.Border");
        slotBox.BorderThickness = new Thickness(1.0f);
        slotBox.CornerRadius = new CornerRadius(4.0f);
        slotBox.Padding = new Thickness(5.0f, 4.0f, 5.0f, 4.0f);

        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 3.0f;

        var lbl = new TextBlock(labelText);
        lbl.FontSize = 10.0f;
        lbl.Width = 66.0f;
        lbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lbl, "Theme.TextSecondary");

        var valClip = new Border();
        valClip.Width = (slotName == "custom_shader_graph") ? 56.0f : 90.0f;
        valClip.ClipToBounds = true;
        valClip.VerticalAlignment = VerticalAlignment.Center;
        var valTxt = new TextBlock("(None)");
        valTxt.FontSize = 9.5f;
        valTxt.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(valTxt, "Theme.TextMuted");
        valClip.Child = valTxt;

        var pickBtn = this.MakeInspectorActionButton("asset_pick", "", this.LocText("TipInspectorPickAsset", "Pick Asset from Project"), "Theme.BgInput", "Theme.TextPrimary", "");
        pickBtn.Width = 22.0f;
        pickBtn.Height = 20.0f;
        pickBtn.Padding = new Thickness(0.0f);
        pickBtn.SetResourceReference("ToolTip", "TipInspectorPickAsset");
        pickBtn.Click += (object s, RoutedEventArgs e) => {
            self.HostOpenQuickOpenForAssetSlot("material:" + capSlot);
        };

        var clrBtn = this.MakeInspectorActionButton("close", "", this.LocText("TipInspectorClearMaterialSlot", "Clear Material Slot"), "Theme.BgInput", "Theme.TextSecondary", "");
        clrBtn.Width = 22.0f;
        clrBtn.Height = 20.0f;
        clrBtn.Padding = new Thickness(0.0f);
        clrBtn.SetResourceReference("ToolTip", "TipInspectorClearMaterialSlot");
        clrBtn.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("propPath", capSlot) +
                         self.EncodePayloadPair("assetPath", "");
            self.DispatchCommand("mat_set_slot", enc);
        };

        row.AddChild(lbl);
        row.AddChild(valClip);
        row.AddChild(pickBtn);
        row.AddChild(clrBtn);
        if (slotName == "custom_shader_graph") {
            this._btnMatOpenGraph = this.MakeInspectorActionButton("graph", this.LocText("BtnOpenGraph", "Graph"), "Open Linked Shader Graph (.agraph)", "Theme.Accent", "Theme.TextOnAccent", "");
            this._btnMatOpenGraph.FontSize = 9.5f;
            this._btnMatOpenGraph.Height = 20.0f;
            this._btnMatOpenGraph.Padding = new Thickness(4.5f, 0.0f, 4.5f, 0.0f);
            this._btnMatOpenGraph.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("mat_open_shader_graph", "");
            };
            row.AddChild(this._btnMatOpenGraph);
        }

        slotBox.Child = row;
        this._matInspPanel.AddChild(slotBox);

        this._materialSlotPaths.Push("material:" + capSlot);
        this._materialSlotElements.Push(slotBox);
        this._materialSlotFilters.Push(capFilter);
        this._matSlotNames.Push(capSlot);
        this._matSlotValueTexts.Push(valTxt);
    }

    private void BuildMaterialInspectorPanel() {
        var self = this;
        this._matInspPanel = new StackPanel();
        this._matInspPanel.Orientation = Orientation.Vertical;
        this._matInspPanel.Spacing = 5.0f;
        this._matInspPanel.Visibility = Visibility.Collapsed;

        var previewBox = new Border();
        previewBox.Width = 224.0f;
        previewBox.Height = 224.0f;
        previewBox.HorizontalAlignment = HorizontalAlignment.Center;
        previewBox.ClipToBounds = true;
        this.BindThemeBackground(previewBox, "Theme.BgCanvas");
        this.BindThemeBorder(previewBox, "Theme.BorderStrong");
        previewBox.BorderThickness = new Thickness(1.0f);
        previewBox.CornerRadius = new CornerRadius(4.0f);
        previewBox.Padding = new Thickness(2.0f);
        this.AssetPreviewImage = new Image();
        this.AssetPreviewImage.FlowDirection = "LeftToRight";
        this.AssetPreviewImage.Source = "viewport://asset_preview";
        this.AssetPreviewImage.Width = 218.0f;
        this.AssetPreviewImage.Height = 218.0f;
        this.AssetPreviewImage.HorizontalAlignment = HorizontalAlignment.Center;
        this.AssetPreviewImage.VerticalAlignment = VerticalAlignment.Center;
        this.AssetPreviewImage.Stretch = Stretch.Uniform;
        previewBox.Child = this.AssetPreviewImage;
        this.WirePreviewOrbitHandlers(previewBox, "mat_preview_orbit");
        this._matInspPanel.AddChild(previewBox);

        var shapeRow = new WrapPanel();
        shapeRow.Orientation = Orientation.Horizontal;
        shapeRow.Spacing = 4.0f;
        shapeRow.HorizontalAlignment = HorizontalAlignment.Center;
        this._btnMatShapeSphere = this.MakeTinyButton(this.LocText("ShapeSphere", "Sphere"), this.LocText("TipShapeSphere", "Preview Material on Sphere"), "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnMatShapeCube = this.MakeTinyButton(this.LocText("ShapeCube", "Cube"), this.LocText("TipShapeCube", "Preview Material on Cube"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnMatShapePlane = this.MakeTinyButton(this.LocText("ShapePlane", "Plane"), this.LocText("TipShapePlane", "Preview Material on Plane"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnMatShapeSphere.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("mat_preview_shape", self.EncodePayloadPair("textPayload", "sphere")); };
        this._btnMatShapeCube.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("mat_preview_shape", self.EncodePayloadPair("textPayload", "cube")); };
        this._btnMatShapePlane.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("mat_preview_shape", self.EncodePayloadPair("textPayload", "plane")); };
        shapeRow.AddChild(this._btnMatShapeSphere);
        shapeRow.AddChild(this._btnMatShapeCube);
        shapeRow.AddChild(this._btnMatShapePlane);
        this._matInspPanel.AddChild(shapeRow);

        var nameRow = new Grid();
        nameRow.SetColumnDefinitions("60,*");
        nameRow.ColumnSpacing = 6.0f;
        var nameLbl = new TextBlock(this.LocText("LblMaterialName", "Name"));
        nameLbl.FontSize = 10.5f;
        nameLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(nameLbl, "Theme.TextSecondary");
        this._matNameBox = new TextBox();
        this.StyleStudioTextBox(this._matNameBox);
        this._matNameBox.MinWidth = 0.0f;
        this._matNameBox.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._matNameBox.Height = 22.0f;
        this._matNameBox.FontSize = 11.0f;
        this._matNameBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter && !self._suppressAssetInspEvents) {
                self.DispatchCommand("mat_set_name", self.EncodePayloadPair("textPayload", self._matNameBox.Text));
                ke.Handled = true;
            }
        };
        this._matNameBox.LostFocus += (object s, RoutedEventArgs re) => {
            if (!self._suppressAssetInspEvents && self._inspectedAssetKindUi == "Material") {
                self.DispatchCommand("mat_set_name", self.EncodePayloadPair("textPayload", self._matNameBox.Text));
            }
        };
        UIElement.SetGridColumn(nameLbl, 0);
        UIElement.SetGridColumn(this._matNameBox, 1);
        nameRow.AddChild(nameLbl);
        nameRow.AddChild(this._matNameBox);
        this._matInspPanel.AddChild(nameRow);

        this._matAlbedoSwatch = new Border();
        this._matAlbedoSwatch.Height = 8.0f;
        this._matAlbedoSwatch.CornerRadius = new CornerRadius(2.0f);
        this.BindThemeBackground(this._matAlbedoSwatch, "Theme.Accent");
        this._matInspPanel.AddChild(this._matAlbedoSwatch);

        this._matAlbedoR = this.MakeUnitSlider(0.0f, 1.0f, 0.85f);
        this._matAlbedoG = this.MakeUnitSlider(0.0f, 1.0f, 0.88f);
        this._matAlbedoB = this.MakeUnitSlider(0.0f, 1.0f, 0.92f);
        this._matMetallicSlider = this.MakeUnitSlider(0.0f, 1.0f, 0.1f);
        this._matRoughnessSlider = this.MakeUnitSlider(0.0f, 1.0f, 0.55f);
        this._matEmissiveR = this.MakeUnitSlider(0.0f, 2.0f, 0.0f);
        this._matEmissiveG = this.MakeUnitSlider(0.0f, 2.0f, 0.0f);
        this._matEmissiveB = this.MakeUnitSlider(0.0f, 2.0f, 0.0f);

        this._matAlbedoR.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => { self._matAlbR = e.NewValue; self.DispatchAlbedoFromSliders(); };
        this._matAlbedoG.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => { self._matAlbG = e.NewValue; self.DispatchAlbedoFromSliders(); };
        this._matAlbedoB.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => { self._matAlbB = e.NewValue; self.DispatchAlbedoFromSliders(); };
        this._matMetallicSlider.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
            if (!self._suppressAssetInspEvents) {
                self.DispatchCommand("mat_set_metallic", self.EncodePayloadPair("floatVal", self.FloatToStr(e.NewValue)));
            }
        };
        this._matRoughnessSlider.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
            if (!self._suppressAssetInspEvents) {
                self.DispatchCommand("mat_set_roughness", self.EncodePayloadPair("floatVal", self.FloatToStr(e.NewValue)));
            }
        };
        this._matEmissiveR.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => { self._matEmR = e.NewValue; self.DispatchEmissiveFromSliders(); };
        this._matEmissiveG.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => { self._matEmG = e.NewValue; self.DispatchEmissiveFromSliders(); };
        this._matEmissiveB.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => { self._matEmB = e.NewValue; self.DispatchEmissiveFromSliders(); };

        this._matInspPanel.AddChild(this.MakeLabeledSliderRow(this.LocText("LblAlbedoR", "Albedo R"), this._matAlbedoR));
        this._matInspPanel.AddChild(this.MakeLabeledSliderRow(this.LocText("LblAlbedoG", "Albedo G"), this._matAlbedoG));
        this._matInspPanel.AddChild(this.MakeLabeledSliderRow(this.LocText("LblAlbedoB", "Albedo B"), this._matAlbedoB));
        this._matInspPanel.AddChild(this.MakeLabeledSliderRow(this.LocText("LblMetallic", "Metallic"), this._matMetallicSlider));
        this._matInspPanel.AddChild(this.MakeLabeledSliderRow(this.LocText("LblRoughness", "Roughness"), this._matRoughnessSlider));
        this._matInspPanel.AddChild(this.MakeLabeledSliderRow(this.LocText("LblEmissiveR", "Emissive R"), this._matEmissiveR));
        this._matInspPanel.AddChild(this.MakeLabeledSliderRow(this.LocText("LblEmissiveG", "Emissive G"), this._matEmissiveG));
        this._matInspPanel.AddChild(this.MakeLabeledSliderRow(this.LocText("LblEmissiveB", "Emissive B"), this._matEmissiveB));

        var flagRow = new WrapPanel();
        flagRow.Orientation = Orientation.Horizontal;
        flagRow.Spacing = 4.0f;
        this._btnMatDoubleSided = this.MakeTinyButton(this.LocText("FlagDoubleSided", "2-Sided"), this.LocText("TipDoubleSided", "Toggle Double-Sided Rendering"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnMatAlphaBlend = this.MakeTinyButton(this.LocText("FlagAlphaBlend", "Alpha"), this.LocText("TipAlphaBlend", "Toggle Alpha Blending"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnMatUnlit = this.MakeTinyButton(this.LocText("FlagUnlit", "Unlit"), this.LocText("TipUnlit", "Toggle Unlit Shading"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnMatDoubleSided.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("mat_set_flags", self.EncodePayloadPair("propPath", "double_sided") + self.EncodePayloadPair("boolVal", self._matDoubleSidedVal ? "0" : "1"));
        };
        this._btnMatAlphaBlend.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("mat_set_flags", self.EncodePayloadPair("propPath", "alpha_blend") + self.EncodePayloadPair("boolVal", self._matAlphaBlendVal ? "0" : "1"));
        };
        this._btnMatUnlit.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("mat_set_flags", self.EncodePayloadPair("propPath", "unlit") + self.EncodePayloadPair("boolVal", self._matUnlitVal ? "0" : "1"));
        };
        flagRow.AddChild(this._btnMatDoubleSided);
        flagRow.AddChild(this._btnMatAlphaBlend);
        flagRow.AddChild(this._btnMatUnlit);
        this._matInspPanel.AddChild(flagRow);

        this.AddMaterialSlotRow("base_color_tex", this.LocText("SlotAlbedoTex", "Albedo Tex"), ".png,.jpg,.jpeg,.bmp,.tga");
        this.AddMaterialSlotRow("normal_tex", this.LocText("SlotNormalTex", "Normal Tex"), ".png,.jpg,.jpeg,.bmp,.tga");
        this.AddMaterialSlotRow("metallic_roughness_tex", this.LocText("SlotMetalRoughTex", "Metal/Rough"), ".png,.jpg,.jpeg,.bmp,.tga");
        this.AddMaterialSlotRow("emissive_tex", this.LocText("SlotEmissiveTex", "Emissive Tex"), ".png,.jpg,.jpeg,.bmp,.tga");
        this.AddMaterialSlotRow("custom_shader_graph", this.LocText("SlotShaderGraph", "Shader Graph"), ".agraph");

        this._matShaderParamsPanel = new StackPanel();
        this._matShaderParamsPanel.Orientation = Orientation.Vertical;
        this._matShaderParamsPanel.Spacing = 3.0f;
        this._matInspPanel.AddChild(this._matShaderParamsPanel);

        this._btnMatSave = this.MakeInspectorActionButton("save", this.LocText("BtnSaveMaterial", "Save Material (.amat)"), this.LocText("TipSaveMaterial", "Save Material Asset to Disk"), "Theme.BgInput", "Theme.TextSecondary", "mat_save");
        this.SetDualIconButtonContent(this._btnMatSave, "save", "BtnSaveMaterial", "Save Material (.amat)", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._matInspPanel.AddChild(this._btnMatSave);
    }

    private string ByteToHex2Str(int v) {
        int c = EditorMath.Clampi(v, 0, 255);
        string hexDigits = "0123456789ABCDEF";
        return hexDigits.Substring(c / 16, 1) + hexDigits.Substring(c % 16, 1);
    }

    internal void SyncMaterialAlbedoSwatchVisual() {
        if (this._matAlbedoSwatch == null) { return; }
        int r = EditorMath.Clampi((int)(Math.Clampf(this._matAlbR, 0.0f, 1.0f) * 255.0f + 0.5f), 0, 255);
        int g = EditorMath.Clampi((int)(Math.Clampf(this._matAlbG, 0.0f, 1.0f) * 255.0f + 0.5f), 0, 255);
        int b = EditorMath.Clampi((int)(Math.Clampf(this._matAlbB, 0.0f, 1.0f) * 255.0f + 0.5f), 0, 255);
        string hex = "#FF" + this.ByteToHex2Str(r) + this.ByteToHex2Str(g) + this.ByteToHex2Str(b);
        this._matAlbedoSwatch.Background = new SolidColorBrush(hex);
    }

    internal void DispatchShaderRgbaParam(string paramId, float r, float g, float b, float a) {
        if (this._suppressAssetInspEvents) { return; }
        string enc = this.EncodePayloadPair("propPath", paramId) +
                     this.EncodePayloadPair("extra.compCount", "4") +
                     this.EncodePayloadPair("extra.v0", this.FloatToStr(r)) +
                     this.EncodePayloadPair("extra.v1", this.FloatToStr(g)) +
                     this.EncodePayloadPair("extra.v2", this.FloatToStr(b)) +
                     this.EncodePayloadPair("extra.v3", this.FloatToStr(a));
        this.DispatchCommand("mat_set_shader_param", enc);
    }

    public void DispatchAlbedoFromSliders() {
        this.SyncMaterialAlbedoSwatchVisual();
        if (this._suppressAssetInspEvents) { return; }
        string enc = this.EncodePayloadPair("extra.colorR", this.FloatToStr(this._matAlbR)) +
                     this.EncodePayloadPair("extra.colorG", this.FloatToStr(this._matAlbG)) +
                     this.EncodePayloadPair("extra.colorB", this.FloatToStr(this._matAlbB)) +
                     this.EncodePayloadPair("extra.colorA", this.FloatToStr(this._matAlbA));
        this.DispatchCommand("mat_set_albedo", enc);
    }

    public void DispatchEmissiveFromSliders() {
        if (this._suppressAssetInspEvents) { return; }
        string enc = this.EncodePayloadPair("extra.colorR", this.FloatToStr(this._matEmR)) +
                     this.EncodePayloadPair("extra.colorG", this.FloatToStr(this._matEmG)) +
                     this.EncodePayloadPair("extra.colorB", this.FloatToStr(this._matEmB)) +
                     this.EncodePayloadPair("extra.colorA", "1.0");
        this.DispatchCommand("mat_set_emissive", enc);
    }

    private void BuildTextureInspectorPanel() {
        var self = this;
        this._texInspPanel = new StackPanel();
        this._texInspPanel.Orientation = Orientation.Vertical;
        this._texInspPanel.Spacing = 5.0f;
        this._texInspPanel.Visibility = Visibility.Collapsed;

        var stageBorder = new Border();
        stageBorder.Width = 206.0f;
        stageBorder.Height = 160.0f;
        stageBorder.HorizontalAlignment = HorizontalAlignment.Center;
        stageBorder.ClipToBounds = true;
        this.BindThemeBackground(stageBorder, "Theme.BgCanvas");
        this.BindThemeBorder(stageBorder, "Theme.BorderStrong");
        stageBorder.BorderThickness = new Thickness(1.0f);
        stageBorder.CornerRadius = new CornerRadius(4.0f);
        stageBorder.Padding = new Thickness(2.0f);

        var stageGrid = new Grid();
        stageGrid.Width = 200.0f;
        stageGrid.Height = 154.0f;
        stageGrid.HorizontalAlignment = HorizontalAlignment.Center;
        stageGrid.VerticalAlignment = VerticalAlignment.Center;
        this.TexturePreviewImage = new Image();
        this.TexturePreviewImage.FlowDirection = "LeftToRight";
        this.TexturePreviewImage.Source = "viewport://asset_preview";
        this.TexturePreviewImage.Width = 200.0f;
        this.TexturePreviewImage.Height = 154.0f;
        this.TexturePreviewImage.HorizontalAlignment = HorizontalAlignment.Center;
        this.TexturePreviewImage.VerticalAlignment = VerticalAlignment.Center;
        this.TexturePreviewImage.Stretch = Stretch.Uniform;

        this.TextureSliceOverlayCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderTextureSliceOverlay(dc);
        });
        this.TextureSliceOverlayCanvas.FlowDirection = "LeftToRight";
        this.TextureSliceOverlayCanvas.Width = 200.0f;
        this.TextureSliceOverlayCanvas.Height = 154.0f;
        this.TextureSliceOverlayCanvas.HorizontalAlignment = HorizontalAlignment.Center;
        this.TextureSliceOverlayCanvas.VerticalAlignment = VerticalAlignment.Center;
        this.TextureSliceOverlayCanvas.IsHitTestVisible = true;
        this.TextureSliceOverlayCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            float cw = self.TextureSliceOverlayCanvas.ActualWidth > 20.0f ? self.TextureSliceOverlayCanvas.ActualWidth : 200.0f;
            float ch = self.TextureSliceOverlayCanvas.ActualHeight > 20.0f ? self.TextureSliceOverlayCanvas.ActualHeight : 154.0f;
            Point pt = e.GetPosition(self.TextureSliceOverlayCanvas);
            self.SelectTextureSliceAtPoint(pt.X, pt.Y, cw, ch);
            e.Handled = true;
        };

        stageGrid.AddChild(this.TexturePreviewImage);
        stageGrid.AddChild(this.TextureSliceOverlayCanvas);
        stageBorder.Child = stageGrid;
        this._texInspPanel.AddChild(stageBorder);

        this._texMetaText = new TextBlock("0x0 RGBA8");
        this._texMetaText.FontSize = 11.0f;
        this.BindThemeForeground(this._texMetaText, "Theme.TextSecondary");
        this._texInspPanel.AddChild(this._texMetaText);

        var fltRow = new WrapPanel();
        fltRow.Orientation = Orientation.Horizontal;
        fltRow.Spacing = 4.0f;
        this._btnTexFilterLinear = this.MakeTinyButton("Linear", "Linear Texture Filtering", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnTexFilterNearest = this.MakeTinyButton("Nearest", "Nearest/Point Texture Filtering", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTexWrapRepeat = this.MakeTinyButton("Repeat", "Repeat Wrap Mode", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnTexWrapClamp = this.MakeTinyButton("Clamp", "Clamp Wrap Mode", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTexSrgb = this.MakeTinyButton("sRGB", "Toggle sRGB Color Space", "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnTexFilterLinear.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("tex_set_import", self.EncodePayloadPair("propPath", "filter") + self.EncodePayloadPair("textPayload", "linear")); };
        this._btnTexFilterNearest.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("tex_set_import", self.EncodePayloadPair("propPath", "filter") + self.EncodePayloadPair("textPayload", "nearest")); };
        this._btnTexWrapRepeat.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("tex_set_import", self.EncodePayloadPair("propPath", "wrap") + self.EncodePayloadPair("textPayload", "repeat")); };
        this._btnTexWrapClamp.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("tex_set_import", self.EncodePayloadPair("propPath", "wrap") + self.EncodePayloadPair("textPayload", "clamp")); };
        this._btnTexSrgb.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("tex_set_import", self.EncodePayloadPair("propPath", "srgb") + self.EncodePayloadPair("boolVal", self._texSrgbVal ? "0" : "1")); };
        fltRow.AddChild(this._btnTexFilterLinear);
        fltRow.AddChild(this._btnTexFilterNearest);
        fltRow.AddChild(this._btnTexWrapRepeat);
        fltRow.AddChild(this._btnTexWrapClamp);
        fltRow.AddChild(this._btnTexSrgb);
        this._texInspPanel.AddChild(fltRow);

        var ppuRow = new StackPanel();
        ppuRow.Orientation = Orientation.Horizontal;
        ppuRow.Spacing = 4.0f;
        var ppuLbl = new TextBlock(this.LocText("LblTexturePpu", "PPU"));
        ppuLbl.FontSize = 10.5f;
        ppuLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(ppuLbl, "Theme.TextSecondary");
        this._texPpuBox = new TextBox();
        this.StyleStudioTextBox(this._texPpuBox);
        this._texPpuBox.Text = "100";
        this._texPpuBox.Width = 64.0f;
        this._texPpuBox.Height = 22.0f;
        this._texPpuBox.SetToolTip(this.BpLoc("TipTexPpu", "Pixels Per World Unit (Enter to apply)", "每世界单位像素数 PPU (回车生效)"));
        this._texPpuBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter && !self._suppressAssetInspEvents && self._inspectedAssetKindUi == "Texture") {
                self.DispatchCommand("tex_set_import", self.EncodePayloadPair("textPayload", "ppu=" + self._texPpuBox.Text));
                ke.Handled = true;
            }
        };
        this._texPpuBox.LostFocus += (object s, RoutedEventArgs re) => {
            if (!self._suppressAssetInspEvents && self._inspectedAssetKindUi == "Texture") {
                self.DispatchCommand("tex_set_import", self.EncodePayloadPair("textPayload", "ppu=" + self._texPpuBox.Text));
            }
        };
        ppuRow.AddChild(ppuLbl);
        ppuRow.AddChild(this._texPpuBox);
        this._texInspPanel.AddChild(ppuRow);

        // Grid Slicer Row (Cols, Rows, Pad, Margin)
        var gridRow = new WrapPanel();
        gridRow.Orientation = Orientation.Horizontal;
        gridRow.Spacing = 2.5f;
        var lblC = new TextBlock("C"); lblC.FontSize = 9.5f; lblC.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblC, "Theme.TextMuted");
        this._texColsBox = new TextBox(); this.StyleStudioTextBox(this._texColsBox); this._texColsBox.Text = "4"; this._texColsBox.Width = 28.0f; this._texColsBox.Height = 22.0f; this._texColsBox.SetToolTip("Columns");
        var lblR = new TextBlock("R"); lblR.FontSize = 9.5f; lblR.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblR, "Theme.TextMuted");
        this._texRowsBox = new TextBox(); this.StyleStudioTextBox(this._texRowsBox); this._texRowsBox.Text = "2"; this._texRowsBox.Width = 28.0f; this._texRowsBox.Height = 22.0f; this._texRowsBox.SetToolTip("Rows");
        var lblP = new TextBlock("P"); lblP.FontSize = 9.5f; lblP.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblP, "Theme.TextMuted");
        this._texPadBox = new TextBox(); this.StyleStudioTextBox(this._texPadBox); this._texPadBox.Text = "0"; this._texPadBox.Width = 26.0f; this._texPadBox.Height = 22.0f; this._texPadBox.SetToolTip("Padding (px)");
        var lblM = new TextBlock("M"); lblM.FontSize = 9.5f; lblM.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblM, "Theme.TextMuted");
        this._texMarginBox = new TextBox(); this.StyleStudioTextBox(this._texMarginBox); this._texMarginBox.Text = "0"; this._texMarginBox.Width = 26.0f; this._texMarginBox.Height = 22.0f; this._texMarginBox.SetToolTip("Outer Margin (px)");
        this._btnTexSliceGrid = this.MakeInspectorActionButton("grid", this.LocText("BtnSliceGrid", "Slice Grid"), this.LocText("TipSliceGrid", "Slice Sprite Sheet by Uniform Grid"), "Theme.Accent", "Theme.TextOnAccent", "");
        this._btnTexSliceGrid.Click += (object s, RoutedEventArgs e) => {
            string spec = self._texColsBox.Text + "," + self._texRowsBox.Text + "," + self._texPadBox.Text + "," + self._texMarginBox.Text;
            self.DispatchCommand("tex_slice_grid", self.EncodePayloadPair("textPayload", spec));
        };
        gridRow.AddChild(lblC); gridRow.AddChild(this._texColsBox);
        gridRow.AddChild(lblR); gridRow.AddChild(this._texRowsBox);
        gridRow.AddChild(lblP); gridRow.AddChild(this._texPadBox);
        gridRow.AddChild(lblM); gridRow.AddChild(this._texMarginBox);
        gridRow.AddChild(this._btnTexSliceGrid);
        this._texInspPanel.AddChild(gridRow);

        // 9-Patch Row (L, R, T, B)
        var nineRow = new WrapPanel();
        nineRow.Orientation = Orientation.Horizontal;
        nineRow.Spacing = 2.5f;
        var lbl9L = new TextBlock("L"); lbl9L.FontSize = 9.5f; lbl9L.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lbl9L, "Theme.TextMuted");
        this._texNineLBox = new TextBox(); this.StyleStudioTextBox(this._texNineLBox); this._texNineLBox.Text = "8"; this._texNineLBox.Width = 28.0f; this._texNineLBox.Height = 22.0f; this._texNineLBox.SetToolTip("Left Border (px)");
        var lbl9R = new TextBlock("R"); lbl9R.FontSize = 9.5f; lbl9R.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lbl9R, "Theme.TextMuted");
        this._texNineRBox = new TextBox(); this.StyleStudioTextBox(this._texNineRBox); this._texNineRBox.Text = "8"; this._texNineRBox.Width = 28.0f; this._texNineRBox.Height = 22.0f; this._texNineRBox.SetToolTip("Right Border (px)");
        var lbl9T = new TextBlock("T"); lbl9T.FontSize = 9.5f; lbl9T.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lbl9T, "Theme.TextMuted");
        this._texNineTBox = new TextBox(); this.StyleStudioTextBox(this._texNineTBox); this._texNineTBox.Text = "8"; this._texNineTBox.Width = 26.0f; this._texNineTBox.Height = 22.0f; this._texNineTBox.SetToolTip("Top Border (px)");
        var lbl9B = new TextBlock("B"); lbl9B.FontSize = 9.5f; lbl9B.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lbl9B, "Theme.TextMuted");
        this._texNineBBox = new TextBox(); this.StyleStudioTextBox(this._texNineBBox); this._texNineBBox.Text = "8"; this._texNineBBox.Width = 26.0f; this._texNineBBox.Height = 22.0f; this._texNineBBox.SetToolTip("Bottom Border (px)");
        this._btnTexSliceNine = this.MakeInspectorActionButton("layout_grid", this.LocText("BtnSliceNinePatch", "9-Patch"), this.LocText("TipSliceNinePatch", "Slice 9-Patch Borders (L/R/T/B)"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTexSliceNine.Click += (object s, RoutedEventArgs e) => {
            string spec = self._texNineLBox.Text + "," + self._texNineRBox.Text + "," + self._texNineTBox.Text + "," + self._texNineBBox.Text;
            self.DispatchCommand("tex_slice_ninepatch", self.EncodePayloadPair("textPayload", spec));
        };
        nineRow.AddChild(lbl9L); nineRow.AddChild(this._texNineLBox);
        nineRow.AddChild(lbl9R); nineRow.AddChild(this._texNineRBox);
        nineRow.AddChild(lbl9T); nineRow.AddChild(this._texNineTBox);
        nineRow.AddChild(lbl9B); nineRow.AddChild(this._texNineBBox);
        nineRow.AddChild(this._btnTexSliceNine);
        this._texInspPanel.AddChild(nineRow);

        this._texSliceSummaryText = new TextBlock("Slices: 0");
        this._texSliceSummaryText.FontSize = 10.5f;
        this.BindThemeForeground(this._texSliceSummaryText, "Theme.TextMuted");
        this._texInspPanel.AddChild(this._texSliceSummaryText);

        // Auto-Slice (Alpha Islands) + Add / Clear Row
        var autoRow = new WrapPanel();
        autoRow.Orientation = Orientation.Horizontal;
        autoRow.Spacing = 2.5f;
        var lblAlpha = new TextBlock("A"); lblAlpha.FontSize = 9.5f; lblAlpha.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblAlpha, "Theme.TextMuted");
        this._texAlphaThreshBox = new TextBox(); this.StyleStudioTextBox(this._texAlphaThreshBox); this._texAlphaThreshBox.Text = "10"; this._texAlphaThreshBox.Width = 28.0f; this._texAlphaThreshBox.Height = 22.0f; this._texAlphaThreshBox.SetToolTip("Alpha Threshold (0-254)");
        this._btnTexAutoSlice = this.MakeInspectorActionButton("spark_slice", this.LocText("BtnAutoSlice", "Auto Slice"), this.LocText("TipAutoSlice", "Automatically detect sprite islands by alpha channel"), "Theme.BgInput", "Theme.AccentHover", "");
        this._btnTexAutoSlice.Click += (object s, RoutedEventArgs e) => {
            string ath = self._texAlphaThreshBox != null ? self._texAlphaThreshBox.Text : "10";
            self.DispatchCommand("tex_slice_auto", self.EncodePayloadPair("textPayload", ath + ",4,1"));
        };
        this._btnTexAddSlice = this.MakeInspectorActionButton("add", "", this.LocText("TipAddSlice", "Add New Sprite Slice"), "Theme.BgInput", "Theme.Success", "");
        this._btnTexAddSlice.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tex_slice_add", "");
        };
        this._btnTexClearSlices = this.MakeInspectorActionButton("trash", "", this.LocText("TipClearSlices", "Clear All Slices"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTexClearSlices.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tex_slice_clear", "");
        };
        autoRow.AddChild(lblAlpha);
        autoRow.AddChild(this._texAlphaThreshBox);
        autoRow.AddChild(this._btnTexAutoSlice);
        autoRow.AddChild(this._btnTexAddSlice);
        autoRow.AddChild(this._btnTexClearSlices);
        this._texInspPanel.AddChild(autoRow);

        // Grid By Cell Size Row (W, H, By Size)
        var cellRow = new WrapPanel();
        cellRow.Orientation = Orientation.Horizontal;
        cellRow.Spacing = 2.5f;
        var lblCW = new TextBlock("W"); lblCW.FontSize = 9.5f; lblCW.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblCW, "Theme.TextMuted");
        this._texCellWBox = new TextBox(); this.StyleStudioTextBox(this._texCellWBox); this._texCellWBox.Text = "64"; this._texCellWBox.Width = 40.0f; this._texCellWBox.Height = 22.0f; this._texCellWBox.SetToolTip("Cell Width (px)");
        var lblCH = new TextBlock("H"); lblCH.FontSize = 9.5f; lblCH.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblCH, "Theme.TextMuted");
        this._texCellHBox = new TextBox(); this.StyleStudioTextBox(this._texCellHBox); this._texCellHBox.Text = "64"; this._texCellHBox.Width = 40.0f; this._texCellHBox.Height = 22.0f; this._texCellHBox.SetToolTip("Cell Height (px)");
        this._btnTexSliceCellSize = this.MakeInspectorActionButton("ruler", this.LocText("BtnSliceBySize", "By Size"), this.LocText("TipSliceBySize", "Slice Sprite Sheet by Fixed Pixel Cell Size (skips empty cells)"), "Theme.BgInput", "Theme.TextPrimary", "");
        this._btnTexSliceCellSize.Click += (object s, RoutedEventArgs e) => {
            string pad = self._texPadBox != null ? self._texPadBox.Text : "0";
            string mrg = self._texMarginBox != null ? self._texMarginBox.Text : "0";
            string spec = self._texCellWBox.Text + "," + self._texCellHBox.Text + "," + pad + "," + mrg + ",1";
            self.DispatchCommand("tex_slice_cellsize", self.EncodePayloadPair("textPayload", spec));
        };
        cellRow.AddChild(lblCW); cellRow.AddChild(this._texCellWBox);
        cellRow.AddChild(lblCH); cellRow.AddChild(this._texCellHBox);
        cellRow.AddChild(this._btnTexSliceCellSize);
        this._texInspPanel.AddChild(cellRow);

        // Selected Slice Inspector Card
        this._texSelSliceCard = new Border();
        this.BindThemeBackground(this._texSelSliceCard, "Theme.BgPanel");
        this.BindThemeBorder(this._texSelSliceCard, "Theme.Border");
        this._texSelSliceCard.BorderThickness = new Thickness(1.0f);
        this._texSelSliceCard.CornerRadius = new CornerRadius(4.0f);
        this._texSelSliceCard.Padding = new Thickness(5.0f, 4.0f, 5.0f, 4.0f);
        this._texSelSliceCard.Visibility = Visibility.Collapsed;

        var selCol = new StackPanel();
        selCol.Orientation = Orientation.Vertical;
        selCol.Spacing = 3.5f;

        var selHdrRow = new WrapPanel();
        selHdrRow.Orientation = Orientation.Horizontal;
        selHdrRow.Spacing = 4.0f;
        this._btnTexSelPrev = this.MakeInspectorActionButton("chevron_left", "", "Previous Slice", "Theme.BgInput", "Theme.TextPrimary", "");
        this._btnTexSelPrev.Click += (object s, RoutedEventArgs e) => {
            if (self._texSliceNames != null && self._texSliceNames.Length > 0) {
                int nextIdx = self._texSelectedSliceIdx > 0 ? (self._texSelectedSliceIdx - 1) : (self._texSliceNames.Length - 1);
                self.DispatchCommand("tex_slice_select", self.EncodePayloadPair("extra.index", EditorMath.IntToStr(nextIdx)));
            }
        };
        this._texSelHeaderText = new TextBlock("Slice 0 / 0");
        this._texSelHeaderText.FontSize = 10.0f;
        this._texSelHeaderText.FontWeight = "SemiBold";
        this._texSelHeaderText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._texSelHeaderText, "Theme.AccentHover");
        this._btnTexSelNext = this.MakeInspectorActionButton("chevron_right", "", "Next Slice", "Theme.BgInput", "Theme.TextPrimary", "");
        this._btnTexSelNext.Click += (object s, RoutedEventArgs e) => {
            if (self._texSliceNames != null && self._texSliceNames.Length > 0) {
                int nextIdx = (self._texSelectedSliceIdx + 1) % self._texSliceNames.Length;
                self.DispatchCommand("tex_slice_select", self.EncodePayloadPair("extra.index", EditorMath.IntToStr(nextIdx)));
            }
        };
        this._btnTexSelDel = this.MakeInspectorActionButton("trash", this.LocText("BtnDelSlice", "Del"), this.LocText("TipDelSlice", "Delete Selected Slice"), "Theme.BgInput", "Theme.Danger", "");
        this._btnTexSelDel.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("tex_slice_delete", self.EncodePayloadPair("extra.index", EditorMath.IntToStr(self._texSelectedSliceIdx)));
        };
        selHdrRow.AddChild(this._btnTexSelPrev);
        selHdrRow.AddChild(this._texSelHeaderText);
        selHdrRow.AddChild(this._btnTexSelNext);
        selHdrRow.AddChild(this._btnTexSelDel);
        selCol.AddChild(selHdrRow);

        var selNameRow = new Grid();
        selNameRow.SetColumnDefinitions("34,*");
        selNameRow.ColumnSpacing = 4.0f;
        var lblSN = new TextBlock("Name"); lblSN.FontSize = 9.5f; lblSN.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblSN, "Theme.TextMuted");
        this._texSelNameBox = new TextBox(); this.StyleStudioTextBox(this._texSelNameBox); this._texSelNameBox.MinWidth = 0.0f; this._texSelNameBox.HorizontalAlignment = HorizontalAlignment.Stretch; this._texSelNameBox.Height = 21.0f;
        this.WireSliceEditBox(this._texSelNameBox);
        UIElement.SetGridColumn(lblSN, 0);
        UIElement.SetGridColumn(this._texSelNameBox, 1);
        selNameRow.AddChild(lblSN); selNameRow.AddChild(this._texSelNameBox);
        selCol.AddChild(selNameRow);

        var selRectRow = new WrapPanel();
        selRectRow.Orientation = Orientation.Horizontal;
        selRectRow.Spacing = 2.0f;
        var lblSX = new TextBlock("X"); lblSX.FontSize = 9.0f; lblSX.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblSX, "Theme.TextMuted");
        this._texSelXBox = new TextBox(); this.StyleStudioTextBox(this._texSelXBox); this._texSelXBox.Width = 38.0f; this._texSelXBox.Height = 21.0f;
        var lblSY = new TextBlock("Y"); lblSY.FontSize = 9.0f; lblSY.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblSY, "Theme.TextMuted");
        this._texSelYBox = new TextBox(); this.StyleStudioTextBox(this._texSelYBox); this._texSelYBox.Width = 38.0f; this._texSelYBox.Height = 21.0f;
        var lblSW = new TextBlock("W"); lblSW.FontSize = 9.0f; lblSW.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblSW, "Theme.TextMuted");
        this._texSelWBox = new TextBox(); this.StyleStudioTextBox(this._texSelWBox); this._texSelWBox.Width = 38.0f; this._texSelWBox.Height = 21.0f;
        var lblSH = new TextBlock("H"); lblSH.FontSize = 9.0f; lblSH.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblSH, "Theme.TextMuted");
        this._texSelHBox = new TextBox(); this.StyleStudioTextBox(this._texSelHBox); this._texSelHBox.Width = 38.0f; this._texSelHBox.Height = 21.0f;
        this.WireSliceEditBox(this._texSelXBox);
        this.WireSliceEditBox(this._texSelYBox);
        this.WireSliceEditBox(this._texSelWBox);
        this.WireSliceEditBox(this._texSelHBox);
        selRectRow.AddChild(lblSX); selRectRow.AddChild(this._texSelXBox);
        selRectRow.AddChild(lblSY); selRectRow.AddChild(this._texSelYBox);
        selRectRow.AddChild(lblSW); selRectRow.AddChild(this._texSelWBox);
        selRectRow.AddChild(lblSH); selRectRow.AddChild(this._texSelHBox);
        selCol.AddChild(selRectRow);

        var selPivRow = new WrapPanel();
        selPivRow.Orientation = Orientation.Horizontal;
        selPivRow.Spacing = 2.5f;
        var lblSP = new TextBlock("Piv"); lblSP.FontSize = 9.0f; lblSP.VerticalAlignment = VerticalAlignment.Center; this.BindThemeForeground(lblSP, "Theme.TextMuted");
        this._texSelPivXBox = new TextBox(); this.StyleStudioTextBox(this._texSelPivXBox); this._texSelPivXBox.Width = 38.0f; this._texSelPivXBox.Height = 21.0f;
        this._texSelPivYBox = new TextBox(); this.StyleStudioTextBox(this._texSelPivYBox); this._texSelPivYBox.Width = 38.0f; this._texSelPivYBox.Height = 21.0f;
        this.WireSliceEditBox(this._texSelPivXBox);
        this.WireSliceEditBox(this._texSelPivYBox);
        this._btnTexPivCenter = this.MakeInspectorActionButton("center", "Ctr", "Set Pivot to Center (0.5, 0.5)", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTexPivCenter.Click += (object s, RoutedEventArgs e) => {
            if (self._texSelPivXBox != null) { self._texSelPivXBox.Text = "0.50"; }
            if (self._texSelPivYBox != null) { self._texSelPivYBox.Text = "0.50"; }
            self.DispatchSelectedSliceEdits();
        };
        this._btnTexPivBottom = this.MakeInspectorActionButton("align_bottom", "Bot", "Set Pivot to Bottom-Center (0.5, 1.0)", "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTexPivBottom.Click += (object s, RoutedEventArgs e) => {
            if (self._texSelPivXBox != null) { self._texSelPivXBox.Text = "0.50"; }
            if (self._texSelPivYBox != null) { self._texSelPivYBox.Text = "1.00"; }
            self.DispatchSelectedSliceEdits();
        };
        this._btnTexPivApplyAll = this.MakeInspectorActionButton("apply", "All", "Apply current Pivot to ALL slices", "Theme.BgInput", "Theme.AccentHover", "");
        this._btnTexPivApplyAll.Click += (object s, RoutedEventArgs e) => {
            float px = self._texSelPivXBox != null ? Math.Clampf(ParseUtil.ParseFloat(self._texSelPivXBox.Text, 0.5f), 0.0f, 1.0f) : 0.5f;
            float py = self._texSelPivYBox != null ? Math.Clampf(ParseUtil.ParseFloat(self._texSelPivYBox.Text, 0.5f), 0.0f, 1.0f) : 0.5f;
            string enc = self.EncodePayloadPair("extra.pivotX", self.FloatToStr(px))
                       + self.EncodePayloadPair("extra.pivotY", self.FloatToStr(py));
            self.DispatchCommand("tex_slice_set_all_pivots", enc);
        };
        selPivRow.AddChild(lblSP); selPivRow.AddChild(this._texSelPivXBox); selPivRow.AddChild(this._texSelPivYBox);
        selPivRow.AddChild(this._btnTexPivCenter); selPivRow.AddChild(this._btnTexPivBottom); selPivRow.AddChild(this._btnTexPivApplyAll);
        selCol.AddChild(selPivRow);

        this._texSelSliceCard.Child = selCol;
        this._texInspPanel.AddChild(this._texSelSliceCard);

        this._btnTexSaveImport = this.MakeInspectorActionButton("save", this.LocText("BtnSaveImport", "Write .import"), this.LocText("TipSaveImport", "Save Texture Import Settings & Sprite Slices to .import"), "Theme.BgInput", "Theme.TextSecondary", "tex_save_import");
        this.SetDualIconButtonContent(this._btnTexSaveImport, "save", "BtnSaveImport", "Write .import", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._texInspPanel.AddChild(this._btnTexSaveImport);

        var motRow = new WrapPanel();
        motRow.Orientation = Orientation.Horizontal;
        motRow.Spacing = 2.5f;
        this._texToMotionPrefixBox = new TextBox();
        this.StyleStudioTextBox(this._texToMotionPrefixBox);
        this._texToMotionPrefixBox.Width = 76.0f;
        this._texToMotionPrefixBox.Height = 22.0f;
        this._texToMotionPrefixBox.PlaceholderText = "Slice filter";
        this._texToMotionPrefixBox.SetToolTip(this.BpLoc("TipTexMotionFilter", "Optional slice name prefix/filter (blank = all slices)", "可选切片名称前缀/过滤（留空导入全部切片）"));

        this._texToMotionClipBox = new TextBox();
        this.StyleStudioTextBox(this._texToMotionClipBox);
        this._texToMotionClipBox.Width = 72.0f;
        this._texToMotionClipBox.Height = 22.0f;
        this._texToMotionClipBox.PlaceholderText = "Clip/State";
        this._texToMotionClipBox.SetToolTip(this.BpLoc("TipTexMotionClip", "Target Clip & State name", "目标片段与状态名称"));

        this._texToMotionFpsBox = new TextBox();
        this.StyleStudioTextBox(this._texToMotionFpsBox);
        this._texToMotionFpsBox.Width = 34.0f;
        this._texToMotionFpsBox.Height = 22.0f;
        this._texToMotionFpsBox.Text = "12";
        this._texToMotionFpsBox.SetToolTip("FPS");

        motRow.AddChild(this._texToMotionPrefixBox);
        motRow.AddChild(this._texToMotionClipBox);
        motRow.AddChild(this._texToMotionFpsBox);
        this._texInspPanel.AddChild(motRow);

        this._btnTexToMotion = this.MakeInspectorActionButton("autokey", this.LocText("BtnTexToMotion", "To .anim2d"), this.LocText("TipTexToMotion", "Generate Sprite Frame Animation Clip (.anim2d)"), "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnTexToMotion, "autokey", "BtnTexToMotion", "To .anim2d", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
        this._btnTexToMotion.Click += (object s, RoutedEventArgs e) => {
            string pfx = self._texToMotionPrefixBox != null ? self._texToMotionPrefixBox.Text : "";
            string cname = self._texToMotionClipBox != null ? self._texToMotionClipBox.Text : "";
            float fps = self._texToMotionFpsBox != null ? ParseUtil.ParseFloat(self._texToMotionFpsBox.Text, 12.0f) : 12.0f;
            if (fps < 1.0f) { fps = 12.0f; }
            string enc = self.EncodePayloadPair("extra.fps", self.FloatToStr(fps))
                       + self.EncodePayloadPair("extra.addState", "1");
            if (pfx != null && pfx.Length > 0) {
                enc = enc + self.EncodePayloadPair("extra.prefix", pfx);
            }
            if (cname != null && cname.Length > 0) {
                enc = enc + self.EncodePayloadPair("extra.clipName", cname);
            }
            self.DispatchCommand("motion_import_atlas_slices", enc);
        };
        this._texInspPanel.AddChild(this._btnTexToMotion);
    }

    private void BuildAudioInspectorPanel() {
        var self = this;
        this._audioInspPanel = new StackPanel();
        this._audioInspPanel.Orientation = Orientation.Vertical;
        this._audioInspPanel.Spacing = 6.0f;
        this._audioInspPanel.Visibility = Visibility.Collapsed;

        this._audioMetaText = new TextBlock("Audio");
        this._audioMetaText.FontSize = 11.0f;
        this.BindThemeForeground(this._audioMetaText, "Theme.TextSecondary");
        this._audioInspPanel.AddChild(this._audioMetaText);

        var wfBorder = new Border();
        this.BindThemeBackground(wfBorder, "Theme.BgCanvas");
        this.BindThemeBorder(wfBorder, "Theme.BorderStrong");
        wfBorder.BorderThickness = new Thickness(1.0f);
        wfBorder.CornerRadius = new CornerRadius(4.0f);
        wfBorder.Padding = new Thickness(2.0f);
        this.AudioWaveformCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderAudioWaveformCanvas(dc);
        });
        this.AudioWaveformCanvas.FlowDirection = "LeftToRight";
        this.AudioWaveformCanvas.Height = 110.0f;
        this.AudioWaveformCanvas.MouseLeftButtonDown += (object s, MouseButtonEventArgs e) => {
            float w = self.AudioWaveformCanvas.ActualWidth > 10.0f ? self.AudioWaveformCanvas.ActualWidth : 240.0f;
            if (ParseUtil.IsValidHandle(self.AudioWaveformCanvas.__nativeHandle)) {
                float lx = Visual_ScreenToLocal(self.AudioWaveformCanvas.__nativeHandle, e.X, e.Y, 0);
                self._audioScrubNorm = Math.Clampf(lx / w, 0.0f, 1.0f);
                self._audioWaveformScrubbing = true;
                self.AudioWaveformCanvas.CaptureMouse();
                self.AudioWaveformCanvas.InvalidateDraw();
                string scrubEnc = self.EncodePayloadPair("floatVal", self.FloatToStr(self._audioScrubNorm)) +
                                  self.EncodePayloadPair("extra.floatPayload", self.FloatToStr(self._audioScrubNorm));
                self.DispatchCommand("audio_preview_scrub", scrubEnc);
                e.Handled = true;
            }
        };
        this.AudioWaveformCanvas.MouseMove += (object s, MouseEventArgs e) => {
            if (!self._audioWaveformScrubbing) { return; }
            float w = self.AudioWaveformCanvas.ActualWidth > 10.0f ? self.AudioWaveformCanvas.ActualWidth : 240.0f;
            if (ParseUtil.IsValidHandle(self.AudioWaveformCanvas.__nativeHandle)) {
                float lx = Visual_ScreenToLocal(self.AudioWaveformCanvas.__nativeHandle, e.X, e.Y, 0);
                self._audioScrubNorm = Math.Clampf(lx / w, 0.0f, 1.0f);
                self.AudioWaveformCanvas.InvalidateDraw();
                string scrubEnc = self.EncodePayloadPair("floatVal", self.FloatToStr(self._audioScrubNorm)) +
                                  self.EncodePayloadPair("extra.floatPayload", self.FloatToStr(self._audioScrubNorm));
                self.DispatchCommand("audio_preview_scrub", scrubEnc);
            }
        };
        this.AudioWaveformCanvas.MouseLeftButtonUp += (object s, MouseButtonEventArgs e) => {
            if (self._audioWaveformScrubbing) {
                self._audioWaveformScrubbing = false;
                self.AudioWaveformCanvas.ReleaseMouseCapture();
                e.Handled = true;
            }
        };
        wfBorder.Child = this.AudioWaveformCanvas;
        this._audioInspPanel.AddChild(wfBorder);

        var btnRow = new StackPanel();
        btnRow.Orientation = Orientation.Horizontal;
        btnRow.Spacing = 6.0f;
        this._btnAudioPlay = this.MakeInspectorActionButton("play", this.LocText("BtnAudioPlay", "Play"), this.LocText("TipAudioPlay", "Audition Audio Clip"), "Theme.BgInput", "Theme.TextSecondary", "audio_preview_play");
        this.SetDualIconButtonContent(this._btnAudioPlay, "play", "BtnAudioPlay", "Play", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._btnAudioStop = this.MakeInspectorActionButton("stop", this.LocText("BtnAudioStop", "Stop"), this.LocText("TipAudioStop", "Stop Audio Audition"), "Theme.BgInput", "Theme.TextSecondary", "audio_preview_stop");
        this.SetDualIconButtonContent(this._btnAudioStop, "stop", "BtnAudioStop", "Stop", "Theme.Danger", "Theme.TextSecondary", 11.5f);
        btnRow.AddChild(this._btnAudioPlay);
        btnRow.AddChild(this._btnAudioStop);
        this._audioInspPanel.AddChild(btnRow);
    }

    private void BuildGltfInspectorPanel() {
        var self = this;
        this._gltfInspPanel = new StackPanel();
        this._gltfInspPanel.Orientation = Orientation.Vertical;
        this._gltfInspPanel.Spacing = 6.0f;
        this._gltfInspPanel.Visibility = Visibility.Collapsed;

        // 1. 3D Orbitable Preview Box
        var previewBox = new Border();
        previewBox.Width = 224.0f;
        previewBox.Height = 224.0f;
        previewBox.HorizontalAlignment = HorizontalAlignment.Center;
        previewBox.ClipToBounds = true;
        this.BindThemeBackground(previewBox, "Theme.BgCanvas");
        this.BindThemeBorder(previewBox, "Theme.BorderStrong");
        previewBox.BorderThickness = new Thickness(1.0f);
        previewBox.CornerRadius = new CornerRadius(4.0f);
        previewBox.Padding = new Thickness(2.0f);
        this.GltfPreviewImage = new Image();
        this.GltfPreviewImage.FlowDirection = "LeftToRight";
        this.GltfPreviewImage.Source = "viewport://asset_preview";
        this.GltfPreviewImage.Width = 218.0f;
        this.GltfPreviewImage.Height = 218.0f;
        this.GltfPreviewImage.HorizontalAlignment = HorizontalAlignment.Center;
        this.GltfPreviewImage.VerticalAlignment = VerticalAlignment.Center;
        this.GltfPreviewImage.Stretch = Stretch.Uniform;
        previewBox.Child = this.GltfPreviewImage;
        this.WirePreviewOrbitHandlers(previewBox, "gltf_preview_orbit");
        this._gltfInspPanel.AddChild(previewBox);

        // 2. Stats, Bounds & Submeshes Card
        var statsCard = new Border();
        this.BindThemeBackground(statsCard, "Theme.BgPanel");
        this.BindThemeBorder(statsCard, "Theme.Border");
        statsCard.BorderThickness = new Thickness(1.0f);
        statsCard.CornerRadius = new CornerRadius(4.0f);
        statsCard.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        var statsStack = new StackPanel();
        statsStack.Orientation = Orientation.Vertical;
        statsStack.Spacing = 3.0f;

        this._gltfStatsText = new TextBlock("");
        this._gltfStatsText.FontSize = 11.0f;
        this._gltfStatsText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._gltfStatsText, "Theme.TextPrimary");

        this._gltfBoundsText = new TextBlock("");
        this._gltfBoundsText.FontSize = 10.5f;
        this._gltfBoundsText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._gltfBoundsText, "Theme.TextSecondary");

        this._gltfMeshNamesText = new TextBlock("");
        this._gltfMeshNamesText.FontSize = 10.0f;
        this._gltfMeshNamesText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._gltfMeshNamesText, "Theme.TextMuted");

        statsStack.AddChild(this._gltfStatsText);
        statsStack.AddChild(this._gltfBoundsText);
        statsStack.AddChild(this._gltfMeshNamesText);
        statsCard.Child = statsStack;
        this._gltfInspPanel.AddChild(statsCard);

        // 3. Skeleton / Socket Bones Card
        var jointsCard = new Border();
        this.BindThemeBackground(jointsCard, "Theme.BgPanel");
        this.BindThemeBorder(jointsCard, "Theme.Border");
        jointsCard.BorderThickness = new Thickness(1.0f);
        jointsCard.CornerRadius = new CornerRadius(4.0f);
        jointsCard.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        this._gltfJointsText = new TextBlock(this.LocText("LblGltfNoSkeleton", "Skeleton: Static Mesh (No Joints)"));
        this._gltfJointsText.FontSize = 10.5f;
        this._gltfJointsText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._gltfJointsText, "Theme.Info");
        jointsCard.Child = this._gltfJointsText;
        this._gltfInspPanel.AddChild(jointsCard);

        // 4. Animation Clips & Playback Card
        var animCard = new Border();
        this.BindThemeBackground(animCard, "Theme.BgPanel");
        this.BindThemeBorder(animCard, "Theme.Border");
        animCard.BorderThickness = new Thickness(1.0f);
        animCard.CornerRadius = new CornerRadius(4.0f);
        animCard.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);
        var animStack = new StackPanel();
        animStack.Orientation = Orientation.Vertical;
        animStack.Spacing = 5.0f;

        var animHdrRow = new Grid();
        animHdrRow.SetColumnDefinitions("*,Auto");
        this._gltfAnimHdrText = new TextBlock(this.LocText("HdrGltfAnimations", "Animation Clips"));
        this._gltfAnimHdrText.FontSize = 10.5f;
        this._gltfAnimHdrText.FontWeight = "Bold";
        this._gltfAnimHdrText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._gltfAnimHdrText, "Theme.AccentHover");
        UIElement.SetGridColumn(this._gltfAnimHdrText, 0);

        this._btnGltfPlayClip = this.MakeInspectorActionButton("play", 
            this.LocText("BtnGltfPlayClip", "Play"),
            this.LocText("TipGltfPlayClip", "Play / Pause 3D Clip Preview"),
            "Theme.BgInput", "Theme.TextSecondary", "gltf_preview_toggle_play");
        this.SetDualIconButtonContent(this._btnGltfPlayClip, "play", "BtnGltfPlayClip", "Play", "Theme.Success", "Theme.TextSecondary", 11.0f);
        UIElement.SetGridColumn(this._btnGltfPlayClip, 1);

        animHdrRow.AddChild(this._gltfAnimHdrText);
        animHdrRow.AddChild(this._btnGltfPlayClip);

        this._gltfClipsWrap = new WrapPanel();
        this._gltfClipsWrap.Orientation = Orientation.Horizontal;
        this._gltfClipsWrap.Spacing = 4.0f;

        animStack.AddChild(animHdrRow);
        animStack.AddChild(this._gltfClipsWrap);
        animCard.Child = animStack;
        this._gltfInspPanel.AddChild(animCard);

        // 5. Import Scale Row
        var scaleCard = new Border();
        this.BindThemeBackground(scaleCard, "Theme.BgPanel");
        this.BindThemeBorder(scaleCard, "Theme.Border");
        scaleCard.BorderThickness = new Thickness(1.0f);
        scaleCard.CornerRadius = new CornerRadius(4.0f);
        scaleCard.Padding = new Thickness(6.0f, 5.0f, 6.0f, 5.0f);

        var scaleRow = new WrapPanel();
        scaleRow.Orientation = Orientation.Horizontal;
        scaleRow.Spacing = 6.0f;

        this._gltfScaleLbl = new TextBlock(this.LocText("LblGltfImportScale", "Import Scale"));
        this._gltfScaleLbl.FontSize = 10.5f;
        this._gltfScaleLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._gltfScaleLbl, "Theme.TextSecondary");

        this._gltfScaleBox = new TextBox();
        this.StyleStudioTextBox(this._gltfScaleBox);
        this._gltfScaleBox.Text = "1.0";
        this._gltfScaleBox.Width = 64.0f;
        this._gltfScaleBox.Height = 22.0f;
        this._gltfScaleBox.FontSize = 11.0f;
        this._gltfScaleBox.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter && !self._suppressAssetInspEvents && self._inspectedAssetKindUi == "MeshGltf") {
                string sc = (self._gltfScaleBox != null && self._gltfScaleBox.Text != null) ? self._gltfScaleBox.Text.Trim() : "1.0";
                if (sc.Length == 0) { sc = "1.0"; }
                self.DispatchCommand("gltf_save_import", self.EncodePayloadPair("textPayload", "scale=" + sc));
                ke.Handled = true;
            }
        };

        this._btnGltfSaveImport = this.MakeInspectorActionButton("save", 
            this.LocText("BtnSaveImport", "Write .import"),
            this.LocText("TipGltfSaveImport", "Save glTF Import Scale to .import Sidecar"),
            "Theme.BgInput", "Theme.TextSecondary", "");
        this.SetDualIconButtonContent(this._btnGltfSaveImport, "save", "BtnSaveImport", "Write .import", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._btnGltfSaveImport.Click += (object s, RoutedEventArgs e) => {
            string sc = (self._gltfScaleBox != null && self._gltfScaleBox.Text != null) ? self._gltfScaleBox.Text.Trim() : "1.0";
            if (sc.Length == 0) { sc = "1.0"; }
            self.DispatchCommand("gltf_save_import", self.EncodePayloadPair("textPayload", "scale=" + sc));
        };

        scaleRow.AddChild(this._gltfScaleLbl);
        scaleRow.AddChild(this._gltfScaleBox);
        scaleRow.AddChild(this._btnGltfSaveImport);
        scaleCard.Child = scaleRow;
        this._gltfInspPanel.AddChild(scaleCard);

        // 6. Prominent Instantiate in Scene Action Button
        this._btnGltfInstantiate = this.MakeMiniButton(
            this.LocText("BtnGltfInstantiate", "Instantiate in Scene"),
            this.LocText("TipGltfInstantiate", "Spawn 3D glTF Entity in Active Scene"),
            "Theme.Accent", "Theme.TextOnAccent", "gltf_instantiate_in_scene");
        this._btnGltfInstantiate.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._btnGltfInstantiate.Height = 26.0f;
        this.SetDualIconButtonContent(this._btnGltfInstantiate, "cube_add", "BtnGltfInstantiate", "Instantiate in Scene", "Theme.TextOnAccent", "Theme.TextOnAccent", 12.0f);
        this._gltfInspPanel.AddChild(this._btnGltfInstantiate);
    }

    private void WireSliceEditBox(TextBox box) {
        if (box == null) { return; }
        var self = this;
        box.KeyDown += (object s, KeyEventArgs ke) => {
            if (ke.Key == KeyCode.Enter && !self._suppressAssetInspEvents) {
                self.DispatchSelectedSliceEdits();
                ke.Handled = true;
            }
        };
        box.LostFocus += (object s, RoutedEventArgs re) => {
            if (!self._suppressAssetInspEvents && self._inspectedAssetKindUi == "Texture") {
                self.DispatchSelectedSliceEdits();
            }
        };
    }

    internal void ComputeTextureUniformFit(float w, float h, ref float outOx, ref float outOy, ref float outDw, ref float outDh) {
        outOx = 0.0f;
        outOy = 0.0f;
        outDw = w;
        outDh = h;
        if (this._texWVal > 0 && this._texHVal > 0 && w > 1.0f && h > 1.0f) {
            float sx = w / (float)this._texWVal;
            float sy = h / (float)this._texHVal;
            float sc = sx < sy ? sx : sy;
            outDw = Math.Maxf(1.0f, (float)this._texWVal * sc);
            outDh = Math.Maxf(1.0f, (float)this._texHVal * sc);
            outOx = (w - outDw) * 0.5f;
            outOy = (h - outDh) * 0.5f;
        }
    }

    internal void SelectTextureSliceAtPoint(float lx, float ly, float w, float h) {
        float ox = 0.0f; float oy = 0.0f; float dw = w; float dh = h;
        this.ComputeTextureUniformFit(w, h, ref ox, ref oy, ref dw, ref dh);
        float u = Math.Clampf((lx - ox) / Math.Maxf(1.0f, dw), 0.0f, 1.0f);
        float v = Math.Clampf((ly - oy) / Math.Maxf(1.0f, dh), 0.0f, 1.0f);
        string enc = this.EncodePayloadPair("extra.u", this.FloatToStr(u))
                   + this.EncodePayloadPair("extra.v", this.FloatToStr(v));
        this.DispatchCommand("tex_slice_select", enc);
    }

    internal void DispatchSelectedSliceEdits() {
        if (this._texSelectedSliceIdx < 0) { return; }
        int pxX = this._texSelXBox != null ? (int)ParseUtil.ParseFloat(this._texSelXBox.Text, (float)this._texSelPxXVal) : this._texSelPxXVal;
        int pxY = this._texSelYBox != null ? (int)ParseUtil.ParseFloat(this._texSelYBox.Text, (float)this._texSelPxYVal) : this._texSelPxYVal;
        int pxW = this._texSelWBox != null ? (int)ParseUtil.ParseFloat(this._texSelWBox.Text, (float)this._texSelPxWVal) : this._texSelPxWVal;
        int pxH = this._texSelHBox != null ? (int)ParseUtil.ParseFloat(this._texSelHBox.Text, (float)this._texSelPxHVal) : this._texSelPxHVal;
        float pivX = this._texSelPivXBox != null ? Math.Clampf(ParseUtil.ParseFloat(this._texSelPivXBox.Text, this._texSelPivXVal), 0.0f, 1.0f) : this._texSelPivXVal;
        float pivY = this._texSelPivYBox != null ? Math.Clampf(ParseUtil.ParseFloat(this._texSelPivYBox.Text, this._texSelPivYVal), 0.0f, 1.0f) : this._texSelPivYVal;
        string nm = this._texSelNameBox != null ? this._texSelNameBox.Text.Trim() : this._texSelNameVal;
        string enc = this.EncodePayloadPair("extra.index", EditorMath.IntToStr(this._texSelectedSliceIdx))
                   + this.EncodePayloadPair("extra.pxX", EditorMath.IntToStr(pxX))
                   + this.EncodePayloadPair("extra.pxY", EditorMath.IntToStr(pxY))
                   + this.EncodePayloadPair("extra.pxW", EditorMath.IntToStr(pxW))
                   + this.EncodePayloadPair("extra.pxH", EditorMath.IntToStr(pxH))
                   + this.EncodePayloadPair("extra.pivotX", this.FloatToStr(pivX))
                   + this.EncodePayloadPair("extra.pivotY", this.FloatToStr(pivY));
        if (nm != null && nm.Length > 0) {
            enc = enc + this.EncodePayloadPair("extra.name", nm);
        }
        this.DispatchCommand("tex_slice_update", enc);
    }

    public void RenderTextureSliceOverlay(DrawingContext dc) {
        float w = this.TextureSliceOverlayCanvas != null && this.TextureSliceOverlayCanvas.ActualWidth > 20.0f ? this.TextureSliceOverlayCanvas.ActualWidth : 200.0f;
        float h = this.TextureSliceOverlayCanvas != null && this.TextureSliceOverlayCanvas.ActualHeight > 20.0f ? this.TextureSliceOverlayCanvas.ActualHeight : 154.0f;
        this.RenderTextureSliceOverlayWithBounds(dc, w, h, true);
    }

    public void RenderAssetStageSliceOverlay(DrawingContext dc) {
        float w = this._assetStageSliceCanvas != null && this._assetStageSliceCanvas.ActualWidth > 20.0f ? this._assetStageSliceCanvas.ActualWidth : 390.0f;
        float h = this._assetStageSliceCanvas != null && this._assetStageSliceCanvas.ActualHeight > 20.0f ? this._assetStageSliceCanvas.ActualHeight : 390.0f;
        this.RenderTextureSliceOverlayWithBounds(dc, w, h, false);
    }

    internal void RenderTextureSliceOverlayWithBounds(DrawingContext dc, float w, float h, bool countInsp) {
        if (dc == null) { return; }
        if (countInsp) { this.TextureSliceOverlayDrawCount += 1; }
        uint boxRgba = this.ThemeRgba("Theme.AccentHover", 210u);
        uint warnRgba = this.ThemeRgba("Theme.Warning", 210u);
        uint fillRgba = this.ThemeRgba("Theme.AccentSubtle", 50u);
        uint selStrokeRgba = this.ThemeRgba("Theme.Success", 255u);
        uint selFillRgba = this.ThemeRgba("Theme.Accent", 68u);
        uint boundsRgba = this.ThemeRgba("Theme.BorderStrong", 160u);
        uint pivRgba = ParseUtil.PackArgb(245u, 250u, 204u, 21u);

        float ox = 0.0f; float oy = 0.0f; float dw = w; float dh = h;
        this.ComputeTextureUniformFit(w, h, ref ox, ref oy, ref dw, ref dh);

        if (this._texWVal > 0 && this._texHVal > 0) {
            dc.StrokeRect(ox, oy, dw, dh, boundsRgba, 1.0f);
        }

        if (this._texSliceU0 == null) { return; }
        for (int i = 0; i < this._texSliceU0.Length; i += 1) {
            float x0 = ox + Math.Clampf(this._texSliceU0[i], 0.0f, 1.0f) * dw;
            float y0 = oy + Math.Clampf(this._texSliceV0[i], 0.0f, 1.0f) * dh;
            float x1 = ox + Math.Clampf(this._texSliceU1[i], 0.0f, 1.0f) * dw;
            float y1 = oy + Math.Clampf(this._texSliceV1[i], 0.0f, 1.0f) * dh;
            float rw = Math.Maxf(1.0f, x1 - x0);
            float rh = Math.Maxf(1.0f, y1 - y0);
            if (i == this._texSelectedSliceIdx) {
                continue;
            }
            dc.FillRect(x0, y0, rw, rh, fillRgba, -1);
            dc.StrokeRect(x0, y0, rw, rh, (i % 2 == 0) ? boxRgba : warnRgba, 1.0f);
        }

        if (this._texSelectedSliceIdx >= 0 && this._texSelectedSliceIdx < this._texSliceU0.Length) {
            int si = this._texSelectedSliceIdx;
            float x0 = ox + Math.Clampf(this._texSliceU0[si], 0.0f, 1.0f) * dw;
            float y0 = oy + Math.Clampf(this._texSliceV0[si], 0.0f, 1.0f) * dh;
            float x1 = ox + Math.Clampf(this._texSliceU1[si], 0.0f, 1.0f) * dw;
            float y1 = oy + Math.Clampf(this._texSliceV1[si], 0.0f, 1.0f) * dh;
            float rw = Math.Maxf(2.0f, x1 - x0);
            float rh = Math.Maxf(2.0f, y1 - y0);
            dc.FillRect(x0, y0, rw, rh, selFillRgba, -1);
            dc.StrokeRect(x0, y0, rw, rh, selStrokeRgba, countInsp ? 1.5f : 2.0f);

            float hs = countInsp ? 3.5f : 5.5f;
            float hh = hs * 0.5f;
            dc.FillRect(x0 - hh, y0 - hh, hs, hs, selStrokeRgba, -1);
            dc.FillRect(x1 - hh, y0 - hh, hs, hs, selStrokeRgba, -1);
            dc.FillRect(x0 - hh, y1 - hh, hs, hs, selStrokeRgba, -1);
            dc.FillRect(x1 - hh, y1 - hh, hs, hs, selStrokeRgba, -1);

            float px = (this._texSlicePivX != null && si < this._texSlicePivX.Length) ? this._texSlicePivX[si] : 0.5f;
            float py = (this._texSlicePivY != null && si < this._texSlicePivY.Length) ? this._texSlicePivY[si] : 0.5f;
            float cx = x0 + Math.Clampf(px, 0.0f, 1.0f) * rw;
            float cy = y0 + Math.Clampf(py, 0.0f, 1.0f) * rh;
            float cr = countInsp ? 3.0f : 5.0f;
            dc.DrawLine(cx - cr, cy, cx + cr, cy, pivRgba, 1.4f);
            dc.DrawLine(cx, cy - cr, cx, cy + cr, pivRgba, 1.4f);

            if (!countInsp && this._texSliceNames != null && si < this._texSliceNames.Length && rw > 28.0f && rh > 16.0f) {
                string lbl = this._texSliceNames[si];
                dc.DrawText(lbl, x0 + 3.0f, y0 + 2.0f, Math.Maxf(24.0f, rw - 6.0f), 14.0f, "", 9.5f, selStrokeRgba, HorizontalAlignment.Left, VerticalAlignment.Top);
            }
        }
    }

    public void RenderAudioWaveformCanvas(DrawingContext dc) {
        float w = this.AudioWaveformCanvas != null && this.AudioWaveformCanvas.ActualWidth > 20.0f ? this.AudioWaveformCanvas.ActualWidth : 240.0f;
        float h = this.AudioWaveformCanvas != null && this.AudioWaveformCanvas.ActualHeight > 20.0f ? this.AudioWaveformCanvas.ActualHeight : 110.0f;
        this.RenderAudioWaveformWithBounds(dc, w, h, true);
    }

    public void RenderAssetStageWaveformCanvas(DrawingContext dc) {
        float w = this._assetStageWaveformCanvas != null && this._assetStageWaveformCanvas.ActualWidth > 20.0f ? this._assetStageWaveformCanvas.ActualWidth : 480.0f;
        float h = this._assetStageWaveformCanvas != null && this._assetStageWaveformCanvas.ActualHeight > 20.0f ? this._assetStageWaveformCanvas.ActualHeight : 190.0f;
        this.RenderAudioWaveformWithBounds(dc, w, h, false);
    }

    internal void RenderAudioWaveformWithBounds(DrawingContext dc, float w, float h, bool countInsp) {
        if (dc == null) { return; }
        if (countInsp) { this.AudioWaveformDrawCount += 1; }
        uint bgRgba = this.ThemeRgba("Theme.BgCanvas", 255u);
        uint borderRgba = this.ThemeRgba("Theme.Border", 255u);
        uint midRgba = this.ThemeRgba("Theme.TextMuted", 180u);
        uint barRgba = this.ThemeRgba("Theme.AccentHover", 255u);
        uint playRgba = this.ThemeRgba("Theme.Danger", 255u);

        dc.FillRect(0.0f, 0.0f, w, h, bgRgba, -1);
        dc.StrokeRect(0.5f, 0.5f, Math.Maxf(1.0f, w - 1.0f), Math.Maxf(1.0f, h - 1.0f), borderRgba, 1.0f);
        float midY = h * 0.5f;
        dc.DrawLine(4.0f, midY, w - 4.0f, midY, midRgba, 1.0f);

        if (this._audioPeaks != null && this._audioPeaks.Length > 0) {
            float plotW = Math.Maxf(8.0f, w - 8.0f);
            float stepX = plotW / (float)this._audioPeaks.Length;
            float barW = Math.Maxf(1.0f, stepX - 0.5f);
            float halfH = Math.Maxf(4.0f, (h - 12.0f) * 0.5f);
            for (int i = 0; i < this._audioPeaks.Length; i += 1) {
                float pk = Math.Clampf(this._audioPeaks[i], 0.0f, 1.0f);
                float bh = Math.Maxf(2.0f, pk * halfH * 2.0f);
                float bx = 4.0f + (float)i * stepX;
                dc.FillRect(bx, midY - bh * 0.5f, barW, bh, barRgba, -1);
            }
        }

        float phX = 4.0f + Math.Clampf(this._audioScrubNorm, 0.0f, 1.0f) * Math.Maxf(8.0f, w - 8.0f);
        dc.DrawLine(phX, 2.0f, phX, h - 2.0f, playRgba, 1.5f);
    }

    public void HostSetAudioScrubPosition(float norm) {
        this._audioScrubNorm = Math.Clampf(norm, 0.0f, 1.0f);
        if (this.AudioWaveformCanvas != null) { this.AudioWaveformCanvas.InvalidateDraw(); }
        if (this._assetStageWaveformCanvas != null) { this._assetStageWaveformCanvas.InvalidateDraw(); }
    }

    public int GetTextureSliceOverlayDrawCount() { return this.TextureSliceOverlayDrawCount; }
    public int GetAudioWaveformDrawCount() { return this.AudioWaveformDrawCount; }

    internal void ApplyInspectorMotionRowDefinitions() {
        if (this.EntityInspectorPanel == null) { return; }
        if (this._anim2dInspSlicesVisible) {
            int rowH = this._anim2dSlicesDrawerExpanded ? EditorMath.RoundToInt(this._anim2dInspSlicesH) : 26;
            this.EntityInspectorPanel.SetRowDefinitions("Auto,Auto,*,Auto,Auto," + (this._anim2dSlicesDrawerExpanded ? "4," : "0,") + EditorMath.IntToStr(rowH));
        } else if (this._smInspParamsVisible) {
            this.EntityInspectorPanel.SetRowDefinitions("Auto,Auto,*,Auto,Auto,4," + EditorMath.IntToStr(EditorMath.RoundToInt(this._smInspParamsH)));
        } else {
            this.EntityInspectorPanel.SetRowDefinitions("Auto,Auto,*,Auto,Auto,0,0");
        }
        if (this._anim2dSlicesSplitter != null) {
            bool anyBottom = (this._anim2dInspSlicesVisible && this._anim2dSlicesDrawerExpanded) || this._smInspParamsVisible;
            this._anim2dSlicesSplitter.Visibility = anyBottom ? Visibility.Visible : Visibility.Collapsed;
        }
    }

    public void HostSetAnim2dInspectorSlicesVisible(bool visible) {
        if (!visible) { this.CancelAnim2dAtlasSelection(); }
        this._anim2dInspSlicesVisible = visible;
        if (this._anim2dInspectorSlicesHost != null) {
            this._anim2dInspectorSlicesHost.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
        }
        this.ApplyInspectorMotionRowDefinitions();
        if (visible) {
            this._anim2dSlicesDrawerExpanded = true;
            this.ApplyInspectorMotionRowDefinitions();
            this.RebuildFilteredAnim2dSlices();
            this.RefreshAnim2dDrawerChrome();
        }
    }

    public void HostSetMotionSmParamsInspectorVisible(bool visible) {
        this._smInspParamsVisible = visible;
        if (this._smInspectorParamsHost != null) {
            this._smInspectorParamsHost.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
        }
        this.ApplyInspectorMotionRowDefinitions();
    }

    public void HostShowEntityInspector() {
        this.HostShowMotionInspector(false, false);
    }

    public void HostShowMotionInspector(bool showSmInspector, bool showAtlasSlices) {
        this._inspectedAssetKindUi = "None";
        this._rightContextModeUi = showSmInspector ? "MotionStateMachine" : "Entity";
        if (this.EntityInspectorPanel != null) { this.EntityInspectorPanel.Visibility = Visibility.Visible; }
        if (this.AssetInspectorHost != null) { this.AssetInspectorHost.Visibility = Visibility.Collapsed; }
        if (this.ContextInspectorHost != null) { this.ContextInspectorHost.Visibility = Visibility.Collapsed; }
        if (this._smInspectorHost != null) {
            this._smInspectorHost.Visibility = showSmInspector ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this.EntityInspector != null) {
            this.EntityInspector.Visibility = showSmInspector ? Visibility.Collapsed : Visibility.Visible;
        }
        this.HostSetAnim2dInspectorSlicesVisible(showAtlasSlices);
        this.HostSetMotionSmParamsInspectorVisible(showSmInspector && !this._motionAnim2dActive);
        if (showSmInspector) {
            this.RebuildSmStageSidebars();
        }
    }

    public void HostShowAssetInspector(string kind) {
        this.EnsureAssetInspectorPanel(kind);
        this._inspectedAssetKindUi = kind == null ? "None" : kind;
        this._rightContextModeUi = this._inspectedAssetKindUi;
        if (this.EntityInspectorPanel != null) { this.EntityInspectorPanel.Visibility = Visibility.Collapsed; }
        if (this.ContextInspectorHost != null) { this.ContextInspectorHost.Visibility = Visibility.Collapsed; }
        if (this.AssetInspectorHost != null) { this.AssetInspectorHost.Visibility = Visibility.Visible; }
        if (this._matInspPanel != null) { this._matInspPanel.Visibility = (kind == "Material") ? Visibility.Visible : Visibility.Collapsed; }
        if (this._texInspPanel != null) { this._texInspPanel.Visibility = (kind == "Texture") ? Visibility.Visible : Visibility.Collapsed; }
        if (this._audioInspPanel != null) { this._audioInspPanel.Visibility = (kind == "Audio") ? Visibility.Visible : Visibility.Collapsed; }
        if (this._gltfInspPanel != null) { this._gltfInspPanel.Visibility = (kind == "MeshGltf") ? Visibility.Visible : Visibility.Collapsed; }
        this.SyncAssetStagePaneVisuals();
    }

    public string HostGetInspectedAssetKind() { return this._inspectedAssetKindUi; }
    public string HostGetInspectedAssetPath() { return this._inspectedAssetPathUi; }

    public void HostSetMaterialInspector(
        string relPath,
        string matName,
        float albR, float albG, float albB, float albA,
        float metallic, float roughness,
        float emR, float emG, float emB,
        bool doubleSided, bool alphaBlend, bool unlit,
        string baseTex, string normalTex, string mrTex, string emTex, string shaderGraph,
        int previewSubject, bool isDirty) {
        this.EnsureAssetInspectorPanel("Material");
        this._suppressAssetInspEvents = true;
        this._inspectedAssetPathUi = relPath == null ? "" : relPath;
        if (this._assetInspKindBadge != null) { this._assetInspKindBadge.Text = isDirty ? "[MAT*]" : "[MAT]"; }
        if (this._assetInspPathText != null) {
            this._assetInspPathText.Text = this._inspectedAssetPathUi;
            this._assetInspPathText.SetToolTip(this._inspectedAssetPathUi);
        }
        if (this._matNameBox != null) { this._matNameBox.Text = matName == null ? "" : matName; }
        this._matAlbR = albR; this._matAlbG = albG; this._matAlbB = albB; this._matAlbA = albA;
        this._matEmR = emR; this._matEmG = emG; this._matEmB = emB;
        this.SyncMaterialAlbedoSwatchVisual();
        if (this._matAlbedoR != null) { this._matAlbedoR.Value = Math.Clampf(albR, 0.0f, 1.0f); }
        if (this._matAlbedoG != null) { this._matAlbedoG.Value = Math.Clampf(albG, 0.0f, 1.0f); }
        if (this._matAlbedoB != null) { this._matAlbedoB.Value = Math.Clampf(albB, 0.0f, 1.0f); }
        if (this._matMetallicSlider != null) { this._matMetallicSlider.Value = Math.Clampf(metallic, 0.0f, 1.0f); }
        if (this._matRoughnessSlider != null) { this._matRoughnessSlider.Value = Math.Clampf(roughness, 0.0f, 1.0f); }
        if (this._matEmissiveR != null) { this._matEmissiveR.Value = Math.Clampf(emR, 0.0f, 2.0f); }
        if (this._matEmissiveG != null) { this._matEmissiveG.Value = Math.Clampf(emG, 0.0f, 2.0f); }
        if (this._matEmissiveB != null) { this._matEmissiveB.Value = Math.Clampf(emB, 0.0f, 2.0f); }
        this._matDoubleSidedVal = doubleSided;
        this._matAlphaBlendVal = alphaBlend;
        this._matUnlitVal = unlit;
        if (this._btnMatDoubleSided != null) {
            this.BindThemeBackground(this._btnMatDoubleSided, doubleSided ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnMatDoubleSided, doubleSided ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnMatAlphaBlend != null) {
            this.BindThemeBackground(this._btnMatAlphaBlend, alphaBlend ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnMatAlphaBlend, alphaBlend ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnMatUnlit != null) {
            this.BindThemeBackground(this._btnMatUnlit, unlit ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnMatUnlit, unlit ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnMatShapeSphere != null) {
            this.BindThemeBackground(this._btnMatShapeSphere, previewSubject == 0 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnMatShapeSphere, previewSubject == 0 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnMatShapeCube != null) {
            this.BindThemeBackground(this._btnMatShapeCube, previewSubject == 1 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnMatShapeCube, previewSubject == 1 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnMatShapePlane != null) {
            this.BindThemeBackground(this._btnMatShapePlane, previewSubject == 2 ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnMatShapePlane, previewSubject == 2 ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }

        string[] vals = new string[] { baseTex, normalTex, mrTex, emTex, shaderGraph };
        for (int i = 0; i < this._matSlotValueTexts.Length && i < vals.Length; i += 1) {
            if (this._matSlotValueTexts[i] != null) {
                string sv = (vals[i] != null && vals[i].Length > 0) ? vals[i] : "(None)";
                this._matSlotValueTexts[i].Text = sv;
            }
        }
        if (this._btnMatOpenGraph != null) {
            this._btnMatOpenGraph.IsEnabled = (shaderGraph != null && shaderGraph.Length > 0);
        }
        this._suppressAssetInspEvents = false;
    }

    public void HostClearMaterialShaderParams() {
        if (this._matShaderParamsPanel != null) {
            this.ClearPanelChildrenSafely(this._matShaderParamsPanel);
        }
    }

    public void HostAddMaterialShaderParam(string nodeId, string opName, int compCount, float v0, float v1, float v2, float v3) {
        if (this._matShaderParamsPanel == null) { return; }
        var self = this;
        string capId = nodeId == null ? "" : nodeId;
        int capComp = compCount >= 4 ? 4 : 1;
        float maxV = (capComp == 4) ? 1.0f : Math.Maxf(8.0f, v0 * 2.0f);
        if (capComp >= 4) {
            var grp = new StackPanel();
            grp.Orientation = Orientation.Vertical;
            grp.Spacing = 2.0f;
            var hdr = new TextBlock(capId + " (RGBA)");
            hdr.FontSize = 10.0f;
            hdr.FontWeight = "SemiBold";
            this.BindThemeForeground(hdr, "Theme.AccentHover");
            grp.AddChild(hdr);

            var slR = this.MakeUnitSlider(0.0f, 1.0f, Math.Clampf(v0, 0.0f, 1.0f));
            var slG = this.MakeUnitSlider(0.0f, 1.0f, Math.Clampf(v1, 0.0f, 1.0f));
            var slB = this.MakeUnitSlider(0.0f, 1.0f, Math.Clampf(v2, 0.0f, 1.0f));
            float capA = v3;
            slR.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
                self.DispatchShaderRgbaParam(capId, slR.Value, slG.Value, slB.Value, capA);
            };
            slG.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
                self.DispatchShaderRgbaParam(capId, slR.Value, slG.Value, slB.Value, capA);
            };
            slB.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
                self.DispatchShaderRgbaParam(capId, slR.Value, slG.Value, slB.Value, capA);
            };
            grp.AddChild(this.MakeLabeledSliderRow("  R", slR));
            grp.AddChild(this.MakeLabeledSliderRow("  G", slG));
            grp.AddChild(this.MakeLabeledSliderRow("  B", slB));
            this._matShaderParamsPanel.AddChild(grp);
            return;
        }
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 4.0f;
        var lbl = new TextBlock(capId + " (" + opName + ")");
        lbl.FontSize = 10.0f;
        lbl.Width = 108.0f;
        lbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lbl, "Theme.TextSecondary");
        var sl = this.MakeUnitSlider(0.0f, maxV, Math.Clampf(v0, 0.0f, maxV));
        sl.Width = 96.0f;
        float capV1 = v1; float capV2 = v2; float capV3 = v3;
        sl.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
            if (!self._suppressAssetInspEvents) {
                string enc = self.EncodePayloadPair("propPath", capId) +
                             self.EncodePayloadPair("extra.compCount", "1") +
                             self.EncodePayloadPair("extra.v0", self.FloatToStr(e.NewValue)) +
                             self.EncodePayloadPair("extra.v1", self.FloatToStr(capV1)) +
                             self.EncodePayloadPair("extra.v2", self.FloatToStr(capV2)) +
                             self.EncodePayloadPair("extra.v3", self.FloatToStr(capV3));
                self.DispatchCommand("mat_set_shader_param", enc);
            }
        };
        row.AddChild(lbl);
        row.AddChild(sl);
        this._matShaderParamsPanel.AddChild(row);
    }

    public void HostSetTextureInspector(string relPath, int texW, int texH, string fmt, string filterMode, string wrapMode, bool srgb, float ppu) {
        this.EnsureAssetInspectorPanel("Texture");
        this._suppressAssetInspEvents = true;
        this._inspectedAssetPathUi = relPath == null ? "" : relPath;
        this._texWVal = texW;
        this._texHVal = texH;
        this._texSrgbVal = srgb;
        if (this._assetInspKindBadge != null) { this._assetInspKindBadge.Text = "[TEX]"; }
        if (this._assetInspPathText != null) {
            this._assetInspPathText.Text = this._inspectedAssetPathUi;
            this._assetInspPathText.SetToolTip(this._inspectedAssetPathUi);
        }
        if (this._texMetaText != null) {
            this._texMetaText.Text = EditorMath.IntToStr(texW) + " x " + EditorMath.IntToStr(texH) + " (" + (fmt == null ? "RGBA8" : fmt) + ")";
        }
        bool isNear = (filterMode == "nearest" || filterMode == "Nearest");
        bool isClamp = (wrapMode == "clamp" || wrapMode == "Clamp");
        if (this._btnTexFilterLinear != null) {
            this.BindThemeBackground(this._btnTexFilterLinear, isNear ? "Theme.BgInput" : "Theme.Accent");
            this.BindThemeForeground(this._btnTexFilterLinear, isNear ? "Theme.TextSecondary" : "Theme.TextOnAccent");
        }
        if (this._btnTexFilterNearest != null) {
            this.BindThemeBackground(this._btnTexFilterNearest, isNear ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTexFilterNearest, isNear ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTexWrapRepeat != null) {
            this.BindThemeBackground(this._btnTexWrapRepeat, isClamp ? "Theme.BgInput" : "Theme.Accent");
            this.BindThemeForeground(this._btnTexWrapRepeat, isClamp ? "Theme.TextSecondary" : "Theme.TextOnAccent");
        }
        if (this._btnTexWrapClamp != null) {
            this.BindThemeBackground(this._btnTexWrapClamp, isClamp ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTexWrapClamp, isClamp ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._btnTexSrgb != null) {
            this.BindThemeBackground(this._btnTexSrgb, srgb ? "Theme.Accent" : "Theme.BgInput");
            this.BindThemeForeground(this._btnTexSrgb, srgb ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        }
        if (this._texPpuBox != null) { this._texPpuBox.Text = this.FloatToStr(ppu); }
        this.SyncAssetStagePaneVisuals();
        this._suppressAssetInspEvents = false;
    }

    public void HostSetTextureSlicerParams(int cols, int rows, int pad, int margin, int nineL, int nineR, int nineT, int nineB) {
        this._suppressAssetInspEvents = true;
        if (this._texColsBox != null) { this._texColsBox.Text = EditorMath.IntToStr(cols > 0 ? cols : 1); }
        if (this._texRowsBox != null) { this._texRowsBox.Text = EditorMath.IntToStr(rows > 0 ? rows : 1); }
        if (this._texPadBox != null) { this._texPadBox.Text = EditorMath.IntToStr(pad >= 0 ? pad : 0); }
        if (this._texMarginBox != null) { this._texMarginBox.Text = EditorMath.IntToStr(margin >= 0 ? margin : 0); }
        if (this._texNineLBox != null) { this._texNineLBox.Text = EditorMath.IntToStr(nineL >= 0 ? nineL : 0); }
        if (this._texNineRBox != null) { this._texNineRBox.Text = EditorMath.IntToStr(nineR >= 0 ? nineR : 0); }
        if (this._texNineTBox != null) { this._texNineTBox.Text = EditorMath.IntToStr(nineT >= 0 ? nineT : 0); }
        if (this._texNineBBox != null) { this._texNineBBox.Text = EditorMath.IntToStr(nineB >= 0 ? nineB : 0); }
        this._suppressAssetInspEvents = false;
    }

    public void HostClearTextureSlices() {
        this._texSliceU0 = new float[0];
        this._texSliceV0 = new float[0];
        this._texSliceU1 = new float[0];
        this._texSliceV1 = new float[0];
        this._texSlicePivX = new float[0];
        this._texSlicePivY = new float[0];
        this._texSliceNames = new string[0];
        this._texSelectedSliceIdx = -1;
        if (this._texSliceSummaryText != null) { this._texSliceSummaryText.Text = "Slices: 0"; }
        if (this._texSelSliceCard != null) { this._texSelSliceCard.Visibility = Visibility.Collapsed; }
        if (this.TextureSliceOverlayCanvas != null) { this.TextureSliceOverlayCanvas.InvalidateDraw(); }
        if (this._assetStageSliceCanvas != null) { this._assetStageSliceCanvas.InvalidateDraw(); }
    }

    public void HostAddTextureSlice(string name, int pxX, int pxY, int pxW, int pxH, float u0, float v0, float u1, float v1) {
        this._texSliceNames.Push(name == null ? "" : name);
        this._texSliceU0.Push(u0);
        this._texSliceV0.Push(v0);
        this._texSliceU1.Push(u1);
        this._texSliceV1.Push(v1);
        this._texSlicePivX.Push(0.5f);
        this._texSlicePivY.Push(0.5f);
        if (this._texSliceSummaryText != null) {
            this._texSliceSummaryText.Text = "Slices: " + EditorMath.IntToStr(this._texSliceNames.Length);
        }
        if (this.TextureSliceOverlayCanvas != null) { this.TextureSliceOverlayCanvas.InvalidateDraw(); }
        if (this._assetStageSliceCanvas != null) { this._assetStageSliceCanvas.InvalidateDraw(); }
    }

    public void HostSetTextureSlicePivot(int idx, float pivX, float pivY) {
        if (this._texSlicePivX == null || idx < 0 || idx >= this._texSlicePivX.Length) { return; }
        this._texSlicePivX[idx] = Math.Clampf(pivX, 0.0f, 1.0f);
        this._texSlicePivY[idx] = Math.Clampf(pivY, 0.0f, 1.0f);
    }

    public void HostSetSelectedTextureSlice(int idx, string name, int pxX, int pxY, int pxW, int pxH, float pivX, float pivY, int cellW, int cellH, int alphaThresh) {
        this._suppressAssetInspEvents = true;
        this._texSelectedSliceIdx = idx;
        this._texSelNameVal = name == null ? "" : name;
        this._texSelPxXVal = pxX;
        this._texSelPxYVal = pxY;
        this._texSelPxWVal = pxW;
        this._texSelPxHVal = pxH;
        this._texSelPivXVal = pivX;
        this._texSelPivYVal = pivY;
        if (this._texCellWBox != null && cellW > 0) { this._texCellWBox.Text = EditorMath.IntToStr(cellW); }
        if (this._texCellHBox != null && cellH > 0) { this._texCellHBox.Text = EditorMath.IntToStr(cellH); }
        if (this._texAlphaThreshBox != null && alphaThresh >= 0) { this._texAlphaThreshBox.Text = EditorMath.IntToStr(alphaThresh); }

        bool hasSel = idx >= 0 && this._texSliceNames != null && idx < this._texSliceNames.Length;
        if (this._texSelSliceCard != null) {
            this._texSelSliceCard.Visibility = hasSel ? Visibility.Visible : Visibility.Collapsed;
        }
        if (hasSel) {
            if (this._texSelHeaderText != null) {
                this._texSelHeaderText.Text = "Slice " + EditorMath.IntToStr(idx + 1) + " / " + EditorMath.IntToStr(this._texSliceNames.Length);
            }
            if (this._texSelNameBox != null) { this._texSelNameBox.Text = this._texSelNameVal; }
            if (this._texSelXBox != null) { this._texSelXBox.Text = EditorMath.IntToStr(pxX); }
            if (this._texSelYBox != null) { this._texSelYBox.Text = EditorMath.IntToStr(pxY); }
            if (this._texSelWBox != null) { this._texSelWBox.Text = EditorMath.IntToStr(pxW); }
            if (this._texSelHBox != null) { this._texSelHBox.Text = EditorMath.IntToStr(pxH); }
            if (this._texSelPivXBox != null) { this._texSelPivXBox.Text = this.FloatToStr(pivX); }
            if (this._texSelPivYBox != null) { this._texSelPivYBox.Text = this.FloatToStr(pivY); }
        }
        this.SyncAssetStagePaneVisuals();
        if (this.TextureSliceOverlayCanvas != null) { this.TextureSliceOverlayCanvas.InvalidateDraw(); }
        if (this._assetStageSliceCanvas != null) { this._assetStageSliceCanvas.InvalidateDraw(); }
        this._suppressAssetInspEvents = false;
    }

    public void HostSetAudioInspector(string relPath, int sampleRate, int channels, int frameCount, float durationSec, bool isPlaying) {
        this.EnsureAssetInspectorPanel("Audio");
        this._inspectedAssetPathUi = relPath == null ? "" : relPath;
        this._audioPlayingUi = isPlaying;
        if (this._assetInspKindBadge != null) { this._assetInspKindBadge.Text = "[AUDIO]"; }
        if (this._assetInspPathText != null) {
            this._assetInspPathText.Text = this._inspectedAssetPathUi;
            this._assetInspPathText.SetToolTip(this._inspectedAssetPathUi);
        }
        if (this._audioMetaText != null) {
            this._audioMetaText.Text = EditorMath.IntToStr(sampleRate) + " Hz | " +
                                       EditorMath.IntToStr(channels) + " ch | " +
                                       this.FloatToStr(durationSec) + "s (" +
                                       EditorMath.IntToStr(frameCount) + " frames)";
        }
        if (this._btnAudioPlay != null) {
            this.BindThemeBackground(this._btnAudioPlay, isPlaying ? "Theme.Accent" : "Theme.BgInput");
            this.SetDualIconButtonContent(
                this._btnAudioPlay,
                "play",
                "BtnAudioPlay",
                "Play",
                isPlaying ? "Theme.TextOnAccent" : "Theme.Success",
                isPlaying ? "Theme.TextOnAccent" : "Theme.TextSecondary",
                11.5f);
        }
        this.SyncAssetStagePaneVisuals();
    }

    public void HostClearAudioPeaks() {
        this._audioPeaks = new float[0];
    }

    public void HostAddAudioPeak(float peak) {
        this._audioPeaks.Push(peak);
    }

    public void HostCommitAudioWaveform() {
        if (this.AudioWaveformCanvas != null) {
            this.AudioWaveformCanvas.InvalidateDraw();
        }
        if (this._assetStageWaveformCanvas != null) {
            this._assetStageWaveformCanvas.InvalidateDraw();
        }
    }

    internal string FormatGltfCsvList(string csv) {
        if (csv == null || csv.Length == 0) { return ""; }
        string[] parts = csv.Split(",");
        string outStr = "";
        int added = 0;
        for (int i = 0; i < parts.Length; i += 1) {
            string p = parts[i] == null ? "" : parts[i].Trim();
            if (p.Length == 0) { continue; }
            if (added > 0) { outStr = outStr + ", "; }
            outStr = outStr + p;
            added += 1;
        }
        return outStr;
    }

    internal void SyncGltfPlayButtonVisual() {
        if (this._btnGltfPlayClip == null) { return; }
        bool playing = this._gltfPlayingUi;
        this.BindThemeBackground(this._btnGltfPlayClip, playing ? "Theme.Accent" : "Theme.BgInput");
        string iconName = playing ? "pause" : "play";
        string locKey = playing ? "BtnGltfPauseClip" : "BtnGltfPlayClip";
        string fbTxt = playing ? "Pause" : "Play";
        string iconBrush = playing ? "Theme.TextOnAccent" : "Theme.Success";
        string textBrush = playing ? "Theme.TextOnAccent" : "Theme.TextSecondary";
        this.SetDualIconButtonContent(this._btnGltfPlayClip, iconName, locKey, fbTxt, iconBrush, textBrush, 11.0f);
        this._btnGltfPlayClip.SetToolTip(this.LocText("TipGltfPlayClip", "Play / Pause 3D Clip Preview"));
    }

    internal void RefreshGltfInspectorTextsAndVisuals() {
        if (this._gltfStatsText != null) {
            this._gltfStatsText.Text =
                this.LocText("LblGltfMeshes", "Meshes") + ": " + EditorMath.IntToStr(this._gltfMeshCountUi) +
                " | " + this.LocText("LblGltfNodes", "Nodes") + ": " + EditorMath.IntToStr(this._gltfNodeCountUi) +
                " | " + this.LocText("LblGltfMats", "Mats") + ": " + EditorMath.IntToStr(this._gltfMatCountUi) +
                " | " + this.LocText("LblGltfTex", "Tex") + ": " + EditorMath.IntToStr(this._gltfTexCountUi) +
                "\n" + this.LocText("LblGltfVertices", "Vertices") + ": " + EditorMath.IntToStr(this._gltfVertCountUi) +
                " | " + this.LocText("LblGltfTriangles", "Triangles") + ": " + EditorMath.IntToStr(this._gltfTriCountUi);
        }
        if (this._gltfBoundsText != null) {
            this._gltfBoundsText.Text = this.LocText("LblGltfBounds", "Bounds") + ": " + (this._gltfBoundsStrUi == null ? "" : this._gltfBoundsStrUi);
        }
        if (this._gltfMeshNamesText != null) {
            string cleanMeshes = this.FormatGltfCsvList(this._gltfMeshNamesCsvUi);
            this._gltfMeshNamesText.Text = cleanMeshes.Length > 0
                ? (this.LocText("LblGltfSubmeshes", "Submeshes") + ": " + cleanMeshes)
                : "";
            this._gltfMeshNamesText.Visibility = cleanMeshes.Length > 0 ? Visibility.Visible : Visibility.Collapsed;
        }
        if (this._gltfJointsText != null) {
            string cleanJoints = this.FormatGltfCsvList(this._gltfJointNamesCsvUi);
            if (cleanJoints.Length > 0) {
                this._gltfJointsText.Text = this.LocText("LblGltfSockets", "Sockets: ") + cleanJoints;
                this.BindThemeForeground(this._gltfJointsText, "Theme.Info");
            } else {
                this._gltfJointsText.Text = this.LocText("LblGltfNoSkeleton", "Skeleton: Static Mesh (No Joints)");
                this.BindThemeForeground(this._gltfJointsText, "Theme.TextMuted");
            }
        }
        this.SyncGltfPlayButtonVisual();
    }

    internal void RebuildGltfClipButtons() {
        if (this._gltfClipsWrap == null) { return; }
        this.ClearPanelChildrenSafely(this._gltfClipsWrap);
        var self = this;
        string raw = this._gltfAnimNamesCsvUi == null ? "" : this._gltfAnimNamesCsvUi;
        string[] parts = raw.Split(",");
        int clipCount = 0;
        for (int i = 0; i < parts.Length; i += 1) {
            string clipName = parts[i] == null ? "" : parts[i].Trim();
            if (clipName.Length == 0) { continue; }
            clipCount += 1;
            string capClip = clipName;
            bool isAct = (clipName == this._gltfActiveClipUi);
            var btn = this.MakeTinyButton(
                clipName,
                this.LocText("TipGltfSelectClip", "Preview Animation Clip: ") + clipName,
                isAct ? "Theme.Accent" : "Theme.BgInput",
                isAct ? "Theme.TextOnAccent" : "Theme.TextSecondary",
                "");
            btn.Click += (object s, RoutedEventArgs e) => {
                self.DispatchCommand("gltf_preview_select_clip", self.EncodePayloadPair("textPayload", capClip));
            };
            this._gltfClipsWrap.AddChild(btn);
        }
        if (clipCount == 0) {
            var emptyTb = new TextBlock(this.LocText("LblGltfNoClips", "(No animation clips)"));
            emptyTb.FontSize = 10.0f;
            this.BindThemeForeground(emptyTb, "Theme.TextMuted");
            this._gltfClipsWrap.AddChild(emptyTb);
        }
    }

    public void HostSetGltfInspector(
        string relPath,
        int meshCount, int nodeCount, int matCount, int texCount, int vertCount, int triCount,
        string boundsStr, string meshNamesStr) {
        this.EnsureAssetInspectorPanel("MeshGltf");
        this._inspectedAssetPathUi = relPath == null ? "" : relPath;
        this._gltfMeshCountUi = meshCount;
        this._gltfNodeCountUi = nodeCount;
        this._gltfMatCountUi = matCount;
        this._gltfTexCountUi = texCount;
        this._gltfVertCountUi = vertCount;
        this._gltfTriCountUi = triCount;
        this._gltfBoundsStrUi = boundsStr == null ? "" : boundsStr;
        this._gltfMeshNamesCsvUi = meshNamesStr == null ? "" : meshNamesStr;
        if (this._assetInspKindBadge != null) { this._assetInspKindBadge.Text = "[glTF]"; }
        if (this._assetInspPathText != null) {
            this._assetInspPathText.Text = this._inspectedAssetPathUi;
            this._assetInspPathText.SetToolTip(this._inspectedAssetPathUi);
        }
        this.RefreshGltfInspectorTextsAndVisuals();
        if (!this._gltfHasExtendedUi) {
            this.RebuildGltfClipButtons();
        }
    }

    public void HostSetGltfInspectorExtended(
        string relPath,
        int meshCount, int nodeCount, int matCount, int texCount, int vertCount, int triCount,
        string boundsStr, string meshNamesCsv, string animNamesCsv, string jointNamesCsv,
        string activeClip, bool isPlaying, float importScale) {
        this.EnsureAssetInspectorPanel("MeshGltf");
        this._suppressAssetInspEvents = true;
        this._gltfHasExtendedUi = true;
        this._inspectedAssetPathUi = relPath == null ? "" : relPath;
        this._gltfMeshCountUi = meshCount;
        this._gltfNodeCountUi = nodeCount;
        this._gltfMatCountUi = matCount;
        this._gltfTexCountUi = texCount;
        this._gltfVertCountUi = vertCount;
        this._gltfTriCountUi = triCount;
        this._gltfBoundsStrUi = boundsStr == null ? "" : boundsStr;
        this._gltfMeshNamesCsvUi = meshNamesCsv == null ? "" : meshNamesCsv;
        this._gltfAnimNamesCsvUi = animNamesCsv == null ? "" : animNamesCsv;
        this._gltfJointNamesCsvUi = jointNamesCsv == null ? "" : jointNamesCsv;
        this._gltfActiveClipUi = activeClip == null ? "" : activeClip;
        this._gltfPlayingUi = isPlaying;
        float safeScale = importScale > 0.0001f ? importScale : 1.0f;
        this._gltfImportScaleUi = safeScale;
        if (this._assetInspKindBadge != null) { this._assetInspKindBadge.Text = "[glTF]"; }
        if (this._assetInspPathText != null) {
            this._assetInspPathText.Text = this._inspectedAssetPathUi;
            this._assetInspPathText.SetToolTip(this._inspectedAssetPathUi);
        }
        if (this._gltfScaleBox != null) {
            this._gltfScaleBox.Text = this.FloatToStr(safeScale);
        }
        this.RefreshGltfInspectorTextsAndVisuals();
        this.RebuildGltfClipButtons();
        this.SyncAssetStagePaneVisuals();
        this._suppressAssetInspEvents = false;
    }

    internal string GetInspectorBackButtonLabel() {
        string target = (this._inspectorBackTargetLabel != null && this._inspectorBackTargetLabel.Length > 0)
            ? this._inspectorBackTargetLabel
            : this.LocText("BtnBackToEntity", "Entity");
        return target;
    }

    public void HostSetInspectorBackTarget(string backLabel) {
        string clean = (backLabel != null) ? backLabel.Trim() : "";
        this._inspectorBackTargetLabel = clean;
        string fullLabel = this.GetInspectorBackButtonLabel();
        string target = clean.Length > 0 ? clean : this.LocText("BtnBackToEntity", "Entity");
        string tip = this.LocText("TipBackToTarget", "Return Inspector to ") + target;
        if (this._btnAssetInspBack != null) {
            this.SetInspectorActionLabel(this._btnAssetInspBack, "chevron_left", fullLabel, "Theme.AccentHover");
            this._btnAssetInspBack.SetToolTip(tip);
        }
        if (this._btnCtxInspBack != null) {
            this.SetInspectorActionLabel(this._btnCtxInspBack, "chevron_left", fullLabel, "Theme.AccentHover");
            this._btnCtxInspBack.SetToolTip(tip);
        }
    }

    private void ApplyLocalizedAssetInspectorUi() {
        if (this._btnAssetInspBack != null) {
            this.SetInspectorActionLabel(this._btnAssetInspBack, "chevron_left", this.GetInspectorBackButtonLabel(), "Theme.AccentHover");
            string target = (this._inspectorBackTargetLabel != null && this._inspectorBackTargetLabel.Length > 0)
                ? this._inspectorBackTargetLabel
                : this.LocText("BtnBackToEntity", "Entity");
            this._btnAssetInspBack.SetToolTip(this.LocText("TipBackToTarget", "Return Inspector to ") + target);
        }
        if (this._btnMatShapeSphere != null) { this._btnMatShapeSphere.SetContent(this.LocText("ShapeSphere", "Sphere")); }
        if (this._btnMatShapeCube != null) { this._btnMatShapeCube.SetContent(this.LocText("ShapeCube", "Cube")); }
        if (this._btnMatShapePlane != null) { this._btnMatShapePlane.SetContent(this.LocText("ShapePlane", "Plane")); }
        if (this._btnMatDoubleSided != null) { this._btnMatDoubleSided.SetContent(this.LocText("FlagDoubleSided", "2-Sided")); }
        if (this._btnMatAlphaBlend != null) { this._btnMatAlphaBlend.SetContent(this.LocText("FlagAlphaBlend", "Alpha")); }
        if (this._btnMatUnlit != null) { this._btnMatUnlit.SetContent(this.LocText("FlagUnlit", "Unlit")); }
        if (this._btnMatOpenGraph != null) { this.SetInspectorActionLabel(this._btnMatOpenGraph, "graph", this.LocText("BtnOpenGraph", "Graph"), "Theme.TextOnAccent"); }
        if (this._btnMatSave != null) {
            this.SetDualIconButtonContent(this._btnMatSave, "save", "BtnSaveMaterial", "Save Material (.amat)", "Theme.Success", "Theme.TextSecondary", 11.5f);
        }
        if (this._btnTexSliceGrid != null) { this.SetInspectorActionLabel(this._btnTexSliceGrid, "grid", this.LocText("BtnSliceGrid", "Slice Grid"), "Theme.TextOnAccent"); }
        if (this._btnTexSliceNine != null) { this.SetInspectorActionLabel(this._btnTexSliceNine, "layout_grid", this.LocText("BtnSliceNinePatch", "9-Patch"), "Theme.TextSecondary"); }
        if (this._btnTexSaveImport != null) {
            this.SetDualIconButtonContent(this._btnTexSaveImport, "save", "BtnSaveImport", "Write .import", "Theme.Success", "Theme.TextSecondary", 11.5f);
        }
        if (this._btnTexToMotion != null) {
            this.SetDualIconButtonContent(this._btnTexToMotion, "autokey", "BtnTexToMotion", "To .anim2d", "Theme.AccentHover", "Theme.TextSecondary", 11.5f);
            this._btnTexToMotion.SetToolTip(this.LocText("TipTexToMotion", "Generate Sprite Frame Animation Clip (.anim2d)"));
        }
        if (this._btnTexAutoSlice != null) { this.SetInspectorActionLabel(this._btnTexAutoSlice, "spark_slice", this.LocText("BtnAutoSlice", "Auto Slice"), "Theme.AccentHover"); }
        if (this._btnTexClearSlices != null) { this._btnTexClearSlices.SetToolTip(this.LocText("TipClearSlices", "Clear All Slices")); }
        if (this._btnTexSliceCellSize != null) { this.SetInspectorActionLabel(this._btnTexSliceCellSize, "ruler", this.LocText("BtnSliceBySize", "By Size"), "Theme.TextPrimary"); }
        if (this._btnTexSelDel != null) { this.SetInspectorActionLabel(this._btnTexSelDel, "trash", this.LocText("BtnDelSlice", "Del"), "Theme.Danger"); }
        if (this._btnAudioPlay != null) {
            this.SetDualIconButtonContent(this._btnAudioPlay, "play", "BtnAudioPlay", "Play", "Theme.Success", "Theme.TextSecondary", 11.5f);
        }
        if (this._btnAudioStop != null) {
            this.SetDualIconButtonContent(this._btnAudioStop, "stop", "BtnAudioStop", "Stop", "Theme.Danger", "Theme.TextSecondary", 11.5f);
        }
        if (this._gltfAnimHdrText != null) {
            this._gltfAnimHdrText.Text = this.LocText("HdrGltfAnimations", "Animation Clips");
        }
        if (this._gltfScaleLbl != null) {
            this._gltfScaleLbl.Text = this.LocText("LblGltfImportScale", "Import Scale");
        }
        if (this._btnGltfSaveImport != null) {
            this.SetDualIconButtonContent(this._btnGltfSaveImport, "save", "BtnSaveImport", "Write .import", "Theme.Success", "Theme.TextSecondary", 11.5f);
            this._btnGltfSaveImport.SetToolTip(this.LocText("TipGltfSaveImport", "Save glTF Import Scale to .import Sidecar"));
        }
        if (this._btnGltfInstantiate != null) {
            this.SetDualIconButtonContent(this._btnGltfInstantiate, "cube_add", "BtnGltfInstantiate", "Instantiate in Scene", "Theme.TextOnAccent", "Theme.TextOnAccent", 12.0f);
            this._btnGltfInstantiate.SetToolTip(this.LocText("TipGltfInstantiate", "Spawn 3D glTF Entity in Active Scene"));
        }
        this.RefreshGltfInspectorTextsAndVisuals();
        this.RebuildGltfClipButtons();
    }
}
