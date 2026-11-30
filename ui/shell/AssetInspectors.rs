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
    public bool _texSrgbVal = true;
    public int _texWVal = 0;
    public int _texHVal = 0;
    public float[] _texSliceU0;
    public float[] _texSliceV0;
    public float[] _texSliceU1;
    public float[] _texSliceV1;
    public string[] _texSliceNames;
    public int TextureSliceOverlayDrawCount = 0;

    // Audio waveform controls & state
    public TextBlock _audioMetaText;
    public Button _btnAudioPlay;
    public Button _btnAudioStop;
    public float[] _audioPeaks;
    public float _audioScrubNorm = 0.0f;
    public bool _audioPlayingUi = false;
    public int AudioWaveformDrawCount = 0;

    // glTF 3D stats controls
    public TextBlock _gltfStatsText;
    public TextBlock _gltfBoundsText;
    public TextBlock _gltfMeshNamesText;

    private ScrollViewer BuildAssetInspectorHost() {
        var self = this;
        this._materialSlotPaths = new string[0];
        this._materialSlotElements = new UIElement[0];
        this._materialSlotFilters = new string[0];
        this._matSlotNames = new string[0];
        this._matSlotValueTexts = new TextBlock[0];
        this._texSliceU0 = new float[0];
        this._texSliceV0 = new float[0];
        this._texSliceU1 = new float[0];
        this._texSliceV1 = new float[0];
        this._texSliceNames = new string[0];
        this._audioPeaks = new float[0];

        this.AssetInspectorHost = new ScrollViewer();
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

        var hdrRow = new StackPanel();
        hdrRow.Orientation = Orientation.Horizontal;
        hdrRow.Spacing = 6.0f;

        this._assetInspKindBadge = new TextBlock("Asset");
        this._assetInspKindBadge.FontSize = 10.5f;
        this._assetInspKindBadge.FontWeight = "Bold";
        this.BindThemeForeground(this._assetInspKindBadge, "Theme.AccentHover");
        this._assetInspKindBadge.VerticalAlignment = VerticalAlignment.Center;

        this._assetInspPathText = new TextBlock("");
        this._assetInspPathText.FontSize = 11.0f;
        this.BindThemeForeground(this._assetInspPathText, "Theme.TextPrimary");
        this._assetInspPathText.VerticalAlignment = VerticalAlignment.Center;

        this._btnAssetInspBack = this.MakeTinyButton(
            this.LocText("BtnBackToEntity", "Entity"),
            this.LocText("TipBackToEntity", "Switch Inspector Back to Selected Entity"),
            "Theme.BgInput", "Theme.TextSecondary", "show_entity_inspector");
        this.SetDualIconButtonContent(this._btnAssetInspBack, "exit_iso", "BtnBackToEntity", "Entity", "Theme.AccentHover", "Theme.TextSecondary", 11.0f);

        hdrRow.AddChild(this._btnAssetInspBack);
        hdrRow.AddChild(this._assetInspKindBadge);
        hdrRow.AddChild(this._assetInspPathText);
        this._assetInspHeader.Child = hdrRow;
        this._assetInspBody.AddChild(this._assetInspHeader);

        // Build all 4 specialized sub-panels
        this.BuildMaterialInspectorPanel();
        this.BuildTextureInspectorPanel();
        this.BuildAudioInspectorPanel();
        this.BuildGltfInspectorPanel();

        this._assetInspBody.AddChild(this._matInspPanel);
        this._assetInspBody.AddChild(this._texInspPanel);
        this._assetInspBody.AddChild(this._audioInspPanel);
        this._assetInspBody.AddChild(this._gltfInspPanel);

        this.AssetInspectorHost.Content = this._assetInspBody;
        return this.AssetInspectorHost;
    }

    private Slider MakeUnitSlider(float minV, float maxV, float initV) {
        var sl = new Slider();
        sl.Minimum = minV;
        sl.Maximum = maxV;
        sl.Value = initV;
        sl.Width = 130.0f;
        sl.VerticalAlignment = VerticalAlignment.Center;
        return sl;
    }

    private StackPanel MakeLabeledSliderRow(string labelText, Slider sl) {
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 6.0f;
        var lbl = new TextBlock(labelText);
        lbl.FontSize = 10.5f;
        lbl.Width = 86.0f;
        lbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lbl, "Theme.TextSecondary");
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
        row.Spacing = 4.0f;

        var lbl = new TextBlock(labelText);
        lbl.FontSize = 10.5f;
        lbl.Width = 78.0f;
        lbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lbl, "Theme.TextSecondary");

        var valTxt = new TextBlock("(None)");
        valTxt.FontSize = 10.0f;
        valTxt.Width = 96.0f;
        valTxt.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(valTxt, "Theme.TextMuted");

        var pickBtn = new Button();
        pickBtn.SetContent(this.LocText("BtnPickSlot", "Pick"));
        pickBtn.FontSize = 10.0f;
        pickBtn.Height = 20.0f;
        pickBtn.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
        pickBtn.CornerRadius = new CornerRadius(4.0f);
        pickBtn.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(pickBtn, "Theme.BorderSubtle");
        this.BindThemeBackground(pickBtn, "Theme.BgInput");
        this.BindThemeForeground(pickBtn, "Theme.TextPrimary");
        this.MarkButtonLocalChrome(pickBtn);
        pickBtn.Click += (object s, RoutedEventArgs e) => {
            self.HostOpenQuickOpenForAssetSlot("material:" + capSlot);
        };

        var clrBtn = new Button();
        clrBtn.SetContent(this.LocText("BtnClear", "Clear"));
        clrBtn.FontSize = 10.0f;
        clrBtn.Height = 20.0f;
        clrBtn.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
        clrBtn.CornerRadius = new CornerRadius(4.0f);
        clrBtn.BorderThickness = new Thickness(1.0f);
        this.BindThemeBorder(clrBtn, "Theme.BorderSubtle");
        this.BindThemeBackground(clrBtn, "Theme.BgInput");
        this.BindThemeForeground(clrBtn, "Theme.TextSecondary");
        this.MarkButtonLocalChrome(clrBtn);
        clrBtn.Click += (object s, RoutedEventArgs e) => {
            string enc = self.EncodePayloadPair("propPath", capSlot) +
                         self.EncodePayloadPair("assetPath", "");
            self.DispatchCommand("mat_set_slot", enc);
        };

        row.AddChild(lbl);
        row.AddChild(valTxt);
        row.AddChild(pickBtn);
        row.AddChild(clrBtn);
        if (slotName == "custom_shader_graph") {
            this._btnMatOpenGraph = new Button();
            this._btnMatOpenGraph.SetContent(this.LocText("BtnOpenGraph", "Graph"));
            this._btnMatOpenGraph.FontSize = 10.0f;
            this._btnMatOpenGraph.Height = 20.0f;
            this._btnMatOpenGraph.Padding = new Thickness(5.0f, 0.0f, 5.0f, 0.0f);
            this._btnMatOpenGraph.CornerRadius = new CornerRadius(4.0f);
            this._btnMatOpenGraph.BorderThickness = new Thickness(1.0f);
            this.BindThemeBorder(this._btnMatOpenGraph, "Theme.BorderSubtle");
            this.BindThemeBackground(this._btnMatOpenGraph, "Theme.Accent");
            this.BindThemeForeground(this._btnMatOpenGraph, "Theme.TextOnAccent");
            this.MarkButtonLocalChrome(this._btnMatOpenGraph);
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
        this.AssetPreviewImage.Stretch = Stretch.Uniform;
        previewBox.Child = this.AssetPreviewImage;
        this.WirePreviewOrbitHandlers(previewBox, "mat_preview_orbit");
        this._matInspPanel.AddChild(previewBox);

        var shapeRow = new StackPanel();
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

        var nameRow = new StackPanel();
        nameRow.Orientation = Orientation.Horizontal;
        nameRow.Spacing = 6.0f;
        var nameLbl = new TextBlock(this.LocText("LblMaterialName", "Name"));
        nameLbl.FontSize = 10.5f;
        nameLbl.Width = 60.0f;
        nameLbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(nameLbl, "Theme.TextSecondary");
        this._matNameBox = new TextBox();
        this._matNameBox.Width = 170.0f;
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

        var flagRow = new StackPanel();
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

        this._btnMatSave = this.MakeTinyButton(this.LocText("BtnSaveMaterial", "Save Material (.amat)"), this.LocText("TipSaveMaterial", "Save Material Asset to Disk"), "Theme.BgInput", "Theme.TextSecondary", "mat_save");
        this.SetDualIconButtonContent(this._btnMatSave, "save", "BtnSaveMaterial", "Save Material (.amat)", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._matInspPanel.AddChild(this._btnMatSave);
    }

    public void DispatchAlbedoFromSliders() {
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
        stageBorder.Width = 224.0f;
        stageBorder.Height = 224.0f;
        stageBorder.HorizontalAlignment = HorizontalAlignment.Center;
        this.BindThemeBackground(stageBorder, "Theme.BgCanvas");
        this.BindThemeBorder(stageBorder, "Theme.BorderStrong");
        stageBorder.BorderThickness = new Thickness(1.0f);
        stageBorder.CornerRadius = new CornerRadius(4.0f);
        stageBorder.Padding = new Thickness(2.0f);

        var stageGrid = new Grid();
        this.TexturePreviewImage = new Image();
        this.TexturePreviewImage.FlowDirection = "LeftToRight";
        this.TexturePreviewImage.Source = "viewport://asset_preview";
        this.TexturePreviewImage.Width = 218.0f;
        this.TexturePreviewImage.Height = 218.0f;
        this.TexturePreviewImage.Stretch = Stretch.Uniform;

        this.TextureSliceOverlayCanvas = new CustomDrawElement((DrawingContext dc) => {
            self.RenderTextureSliceOverlay(dc);
        });
        this.TextureSliceOverlayCanvas.FlowDirection = "LeftToRight";
        this.TextureSliceOverlayCanvas.Width = 218.0f;
        this.TextureSliceOverlayCanvas.Height = 218.0f;
        this.TextureSliceOverlayCanvas.IsHitTestVisible = false;

        stageGrid.AddChild(this.TexturePreviewImage);
        stageGrid.AddChild(this.TextureSliceOverlayCanvas);
        stageBorder.Child = stageGrid;
        this._texInspPanel.AddChild(stageBorder);

        this._texMetaText = new TextBlock("0x0 RGBA8");
        this._texMetaText.FontSize = 11.0f;
        this.BindThemeForeground(this._texMetaText, "Theme.TextSecondary");
        this._texInspPanel.AddChild(this._texMetaText);

        var fltRow = new StackPanel();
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
        this._texPpuBox.Text = "100";
        this._texPpuBox.Width = 64.0f;
        this._texPpuBox.Height = 22.0f;
        this._texPpuBox.LostFocus += (object s, RoutedEventArgs re) => {
            if (!self._suppressAssetInspEvents && self._inspectedAssetKindUi == "Texture") {
                self.DispatchCommand("tex_set_import", self.EncodePayloadPair("textPayload", "ppu=" + self._texPpuBox.Text));
            }
        };
        ppuRow.AddChild(ppuLbl);
        ppuRow.AddChild(this._texPpuBox);
        this._texInspPanel.AddChild(ppuRow);

        // Grid Slicer Row
        var gridRow = new StackPanel();
        gridRow.Orientation = Orientation.Horizontal;
        gridRow.Spacing = 3.0f;
        this._texColsBox = new TextBox(); this._texColsBox.Text = "4"; this._texColsBox.Width = 34.0f; this._texColsBox.Height = 22.0f;
        this._texRowsBox = new TextBox(); this._texRowsBox.Text = "2"; this._texRowsBox.Width = 34.0f; this._texRowsBox.Height = 22.0f;
        this._texPadBox = new TextBox(); this._texPadBox.Text = "0"; this._texPadBox.Width = 34.0f; this._texPadBox.Height = 22.0f;
        this._texMarginBox = new TextBox(); this._texMarginBox.Text = "0"; this._texMarginBox.Width = 34.0f; this._texMarginBox.Height = 22.0f;
        this._btnTexSliceGrid = this.MakeTinyButton(this.LocText("BtnSliceGrid", "Slice Grid"), this.LocText("TipSliceGrid", "Slice Sprite Sheet by Uniform Grid"), "Theme.BgSelected", "Theme.TextOnAccent", "");
        this._btnTexSliceGrid.Click += (object s, RoutedEventArgs e) => {
            string spec = self._texColsBox.Text + "," + self._texRowsBox.Text + "," + self._texPadBox.Text + "," + self._texMarginBox.Text;
            self.DispatchCommand("tex_slice_grid", self.EncodePayloadPair("textPayload", spec));
        };
        gridRow.AddChild(this._texColsBox);
        gridRow.AddChild(this._texRowsBox);
        gridRow.AddChild(this._texPadBox);
        gridRow.AddChild(this._texMarginBox);
        gridRow.AddChild(this._btnTexSliceGrid);
        this._texInspPanel.AddChild(gridRow);

        // 9-Patch Row
        var nineRow = new StackPanel();
        nineRow.Orientation = Orientation.Horizontal;
        nineRow.Spacing = 3.0f;
        this._texNineLBox = new TextBox(); this._texNineLBox.Text = "8"; this._texNineLBox.Width = 34.0f; this._texNineLBox.Height = 22.0f;
        this._texNineRBox = new TextBox(); this._texNineRBox.Text = "8"; this._texNineRBox.Width = 34.0f; this._texNineRBox.Height = 22.0f;
        this._texNineTBox = new TextBox(); this._texNineTBox.Text = "8"; this._texNineTBox.Width = 34.0f; this._texNineTBox.Height = 22.0f;
        this._texNineBBox = new TextBox(); this._texNineBBox.Text = "8"; this._texNineBBox.Width = 34.0f; this._texNineBBox.Height = 22.0f;
        this._btnTexSliceNine = this.MakeTinyButton(this.LocText("BtnSliceNinePatch", "9-Patch"), this.LocText("TipSliceNinePatch", "Slice 9-Patch Borders (L/R/T/B)"), "Theme.BgInput", "Theme.TextSecondary", "");
        this._btnTexSliceNine.Click += (object s, RoutedEventArgs e) => {
            string spec = self._texNineLBox.Text + "," + self._texNineRBox.Text + "," + self._texNineTBox.Text + "," + self._texNineBBox.Text;
            self.DispatchCommand("tex_slice_ninepatch", self.EncodePayloadPair("textPayload", spec));
        };
        nineRow.AddChild(this._texNineLBox);
        nineRow.AddChild(this._texNineRBox);
        nineRow.AddChild(this._texNineTBox);
        nineRow.AddChild(this._texNineBBox);
        nineRow.AddChild(this._btnTexSliceNine);
        this._texInspPanel.AddChild(nineRow);

        this._texSliceSummaryText = new TextBlock("Slices: 0");
        this._texSliceSummaryText.FontSize = 10.5f;
        this.BindThemeForeground(this._texSliceSummaryText, "Theme.TextMuted");
        this._texInspPanel.AddChild(this._texSliceSummaryText);

        this._btnTexSaveImport = this.MakeTinyButton(this.LocText("BtnSaveImport", "Write .import"), this.LocText("TipSaveImport", "Save Texture Import Settings & Sprite Slices to .import"), "Theme.BgInput", "Theme.TextSecondary", "tex_save_import");
        this.SetDualIconButtonContent(this._btnTexSaveImport, "save", "BtnSaveImport", "Write .import", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._texInspPanel.AddChild(this._btnTexSaveImport);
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
                self.AudioWaveformCanvas.InvalidateDraw();
            }
        };
        wfBorder.Child = this.AudioWaveformCanvas;
        this._audioInspPanel.AddChild(wfBorder);

        var btnRow = new StackPanel();
        btnRow.Orientation = Orientation.Horizontal;
        btnRow.Spacing = 6.0f;
        this._btnAudioPlay = this.MakeTinyButton(this.LocText("BtnAudioPlay", "Play"), this.LocText("TipAudioPlay", "Audition Audio Clip"), "Theme.BgInput", "Theme.TextSecondary", "audio_preview_play");
        this.SetDualIconButtonContent(this._btnAudioPlay, "play", "BtnAudioPlay", "Play", "Theme.Success", "Theme.TextSecondary", 11.5f);
        this._btnAudioStop = this.MakeTinyButton(this.LocText("BtnAudioStop", "Stop"), this.LocText("TipAudioStop", "Stop Audio Audition"), "Theme.BgInput", "Theme.TextSecondary", "audio_preview_stop");
        this.SetDualIconButtonContent(this._btnAudioStop, "stop", "BtnAudioStop", "Stop", "Theme.Danger", "Theme.TextSecondary", 11.5f);
        btnRow.AddChild(this._btnAudioPlay);
        btnRow.AddChild(this._btnAudioStop);
        this._audioInspPanel.AddChild(btnRow);
    }

    private void BuildGltfInspectorPanel() {
        this._gltfInspPanel = new StackPanel();
        this._gltfInspPanel.Orientation = Orientation.Vertical;
        this._gltfInspPanel.Spacing = 5.0f;
        this._gltfInspPanel.Visibility = Visibility.Collapsed;

        var previewBox = new Border();
        previewBox.Width = 224.0f;
        previewBox.Height = 224.0f;
        previewBox.HorizontalAlignment = HorizontalAlignment.Center;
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
        this.GltfPreviewImage.Stretch = Stretch.Uniform;
        previewBox.Child = this.GltfPreviewImage;
        this.WirePreviewOrbitHandlers(previewBox, "gltf_preview_orbit");
        this._gltfInspPanel.AddChild(previewBox);

        this._gltfStatsText = new TextBlock("");
        this._gltfStatsText.FontSize = 11.0f;
        this.BindThemeForeground(this._gltfStatsText, "Theme.TextPrimary");
        this._gltfBoundsText = new TextBlock("");
        this._gltfBoundsText.FontSize = 10.5f;
        this.BindThemeForeground(this._gltfBoundsText, "Theme.TextSecondary");
        this._gltfMeshNamesText = new TextBlock("");
        this._gltfMeshNamesText.FontSize = 10.0f;
        this.BindThemeForeground(this._gltfMeshNamesText, "Theme.TextMuted");
        this._gltfInspPanel.AddChild(this._gltfStatsText);
        this._gltfInspPanel.AddChild(this._gltfBoundsText);
        this._gltfInspPanel.AddChild(this._gltfMeshNamesText);
    }

    public void RenderTextureSliceOverlay(DrawingContext dc) {
        if (dc == null) { return; }
        this.TextureSliceOverlayDrawCount += 1;
        float w = this.TextureSliceOverlayCanvas != null && this.TextureSliceOverlayCanvas.ActualWidth > 20.0f ? this.TextureSliceOverlayCanvas.ActualWidth : 218.0f;
        float h = this.TextureSliceOverlayCanvas != null && this.TextureSliceOverlayCanvas.ActualHeight > 20.0f ? this.TextureSliceOverlayCanvas.ActualHeight : 218.0f;

        uint boxRgba = this.ThemeRgba("Theme.AccentHover", 220u);
        uint warnRgba = this.ThemeRgba("Theme.Warning", 220u);
        uint fillRgba = this.ThemeRgba("Theme.AccentSubtle", 60u);

        if (this._texSliceU0 == null) { return; }
        for (int i = 0; i < this._texSliceU0.Length; i += 1) {
            float x0 = Math.Clampf(this._texSliceU0[i], 0.0f, 1.0f) * w;
            float y0 = Math.Clampf(this._texSliceV0[i], 0.0f, 1.0f) * h;
            float x1 = Math.Clampf(this._texSliceU1[i], 0.0f, 1.0f) * w;
            float y1 = Math.Clampf(this._texSliceV1[i], 0.0f, 1.0f) * h;
            float rw = Math.Maxf(1.0f, x1 - x0);
            float rh = Math.Maxf(1.0f, y1 - y0);
            dc.FillRect(x0, y0, rw, rh, fillRgba, -1);
            dc.StrokeRect(x0, y0, rw, rh, (i % 2 == 0) ? boxRgba : warnRgba, 1.0f);
        }
    }

    public void RenderAudioWaveformCanvas(DrawingContext dc) {
        if (dc == null) { return; }
        this.AudioWaveformDrawCount += 1;
        float w = this.AudioWaveformCanvas != null && this.AudioWaveformCanvas.ActualWidth > 20.0f ? this.AudioWaveformCanvas.ActualWidth : 240.0f;
        float h = this.AudioWaveformCanvas != null && this.AudioWaveformCanvas.ActualHeight > 20.0f ? this.AudioWaveformCanvas.ActualHeight : 110.0f;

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

    public int GetTextureSliceOverlayDrawCount() { return this.TextureSliceOverlayDrawCount; }
    public int GetAudioWaveformDrawCount() { return this.AudioWaveformDrawCount; }

    public void HostShowEntityInspector() {
        this._inspectedAssetKindUi = "None";
        this._rightContextModeUi = "Entity";
        if (this.EntityInspectorPanel != null) { this.EntityInspectorPanel.Visibility = Visibility.Visible; }
        if (this.AssetInspectorHost != null) { this.AssetInspectorHost.Visibility = Visibility.Collapsed; }
        if (this.ContextInspectorHost != null) { this.ContextInspectorHost.Visibility = Visibility.Collapsed; }
    }

    public void HostShowAssetInspector(string kind) {
        this._inspectedAssetKindUi = kind == null ? "None" : kind;
        this._rightContextModeUi = this._inspectedAssetKindUi;
        if (this.EntityInspectorPanel != null) { this.EntityInspectorPanel.Visibility = Visibility.Collapsed; }
        if (this.ContextInspectorHost != null) { this.ContextInspectorHost.Visibility = Visibility.Collapsed; }
        if (this.AssetInspectorHost != null) { this.AssetInspectorHost.Visibility = Visibility.Visible; }
        if (this._matInspPanel != null) { this._matInspPanel.Visibility = (kind == "Material") ? Visibility.Visible : Visibility.Collapsed; }
        if (this._texInspPanel != null) { this._texInspPanel.Visibility = (kind == "Texture") ? Visibility.Visible : Visibility.Collapsed; }
        if (this._audioInspPanel != null) { this._audioInspPanel.Visibility = (kind == "Audio") ? Visibility.Visible : Visibility.Collapsed; }
        if (this._gltfInspPanel != null) { this._gltfInspPanel.Visibility = (kind == "MeshGltf") ? Visibility.Visible : Visibility.Collapsed; }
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
        this._suppressAssetInspEvents = true;
        this._inspectedAssetPathUi = relPath == null ? "" : relPath;
        if (this._assetInspKindBadge != null) { this._assetInspKindBadge.Text = isDirty ? "[MAT*]" : "[MAT]"; }
        if (this._assetInspPathText != null) { this._assetInspPathText.Text = this._inspectedAssetPathUi; }
        if (this._matNameBox != null) { this._matNameBox.Text = matName == null ? "" : matName; }
        this._matAlbR = albR; this._matAlbG = albG; this._matAlbB = albB; this._matAlbA = albA;
        this._matEmR = emR; this._matEmG = emG; this._matEmB = emB;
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
        if (this._btnMatDoubleSided != null) { this.BindThemeBackground(this._btnMatDoubleSided, doubleSided ? "Theme.Accent" : "Theme.BgInput"); }
        if (this._btnMatAlphaBlend != null) { this.BindThemeBackground(this._btnMatAlphaBlend, alphaBlend ? "Theme.Accent" : "Theme.BgInput"); }
        if (this._btnMatUnlit != null) { this.BindThemeBackground(this._btnMatUnlit, unlit ? "Theme.Accent" : "Theme.BgInput"); }
        if (this._btnMatShapeSphere != null) { this.BindThemeBackground(this._btnMatShapeSphere, previewSubject == 0 ? "Theme.Accent" : "Theme.BgInput"); }
        if (this._btnMatShapeCube != null) { this.BindThemeBackground(this._btnMatShapeCube, previewSubject == 1 ? "Theme.Accent" : "Theme.BgInput"); }
        if (this._btnMatShapePlane != null) { this.BindThemeBackground(this._btnMatShapePlane, previewSubject == 2 ? "Theme.Accent" : "Theme.BgInput"); }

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
            this._matShaderParamsPanel.ClearChildren();
        }
    }

    public void HostAddMaterialShaderParam(string nodeId, string opName, int compCount, float v0, float v1, float v2, float v3) {
        if (this._matShaderParamsPanel == null) { return; }
        var self = this;
        string capId = nodeId == null ? "" : nodeId;
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 4.0f;
        var lbl = new TextBlock(capId + " (" + opName + ")");
        lbl.FontSize = 10.0f;
        lbl.Width = 108.0f;
        lbl.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(lbl, "Theme.TextSecondary");
        var sl = this.MakeUnitSlider(0.0f, 1.0f, Math.Clampf(v0, 0.0f, 1.0f));
        sl.Width = 96.0f;
        float capV1 = v1; float capV2 = v2; float capV3 = v3;
        sl.ValueChanged += (object s, RoutedPropertyChangedEventArgs<float> e) => {
            if (!self._suppressAssetInspEvents) {
                string enc = self.EncodePayloadPair("propPath", capId) +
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
        this._suppressAssetInspEvents = true;
        this._inspectedAssetPathUi = relPath == null ? "" : relPath;
        this._texWVal = texW;
        this._texHVal = texH;
        this._texSrgbVal = srgb;
        if (this._assetInspKindBadge != null) { this._assetInspKindBadge.Text = "[TEX]"; }
        if (this._assetInspPathText != null) { this._assetInspPathText.Text = this._inspectedAssetPathUi; }
        if (this._texMetaText != null) {
            this._texMetaText.Text = EditorMath.IntToStr(texW) + " x " + EditorMath.IntToStr(texH) + " (" + (fmt == null ? "RGBA8" : fmt) + ")";
        }
        bool isNear = (filterMode == "nearest" || filterMode == "Nearest");
        bool isClamp = (wrapMode == "clamp" || wrapMode == "Clamp");
        if (this._btnTexFilterLinear != null) { this.BindThemeBackground(this._btnTexFilterLinear, isNear ? "Theme.BgInput" : "Theme.Accent"); }
        if (this._btnTexFilterNearest != null) { this.BindThemeBackground(this._btnTexFilterNearest, isNear ? "Theme.Accent" : "Theme.BgInput"); }
        if (this._btnTexWrapRepeat != null) { this.BindThemeBackground(this._btnTexWrapRepeat, isClamp ? "Theme.BgInput" : "Theme.Accent"); }
        if (this._btnTexWrapClamp != null) { this.BindThemeBackground(this._btnTexWrapClamp, isClamp ? "Theme.Accent" : "Theme.BgInput"); }
        if (this._btnTexSrgb != null) { this.BindThemeBackground(this._btnTexSrgb, srgb ? "Theme.Accent" : "Theme.BgInput"); }
        if (this._texPpuBox != null) { this._texPpuBox.Text = this.FloatToStr(ppu); }
        this._suppressAssetInspEvents = false;
    }

    public void HostClearTextureSlices() {
        this._texSliceU0 = new float[0];
        this._texSliceV0 = new float[0];
        this._texSliceU1 = new float[0];
        this._texSliceV1 = new float[0];
        this._texSliceNames = new string[0];
        if (this._texSliceSummaryText != null) { this._texSliceSummaryText.Text = "Slices: 0"; }
        if (this.TextureSliceOverlayCanvas != null) { this.TextureSliceOverlayCanvas.InvalidateDraw(); }
    }

    public void HostAddTextureSlice(string name, int pxX, int pxY, int pxW, int pxH, float u0, float v0, float u1, float v1) {
        this._texSliceNames.Push(name == null ? "" : name);
        this._texSliceU0.Push(u0);
        this._texSliceV0.Push(v0);
        this._texSliceU1.Push(u1);
        this._texSliceV1.Push(v1);
        if (this._texSliceSummaryText != null) {
            this._texSliceSummaryText.Text = "Slices: " + EditorMath.IntToStr(this._texSliceNames.Length);
        }
        if (this.TextureSliceOverlayCanvas != null) { this.TextureSliceOverlayCanvas.InvalidateDraw(); }
    }

    public void HostSetAudioInspector(string relPath, int sampleRate, int channels, int frameCount, float durationSec, bool isPlaying) {
        this._inspectedAssetPathUi = relPath == null ? "" : relPath;
        this._audioPlayingUi = isPlaying;
        if (this._assetInspKindBadge != null) { this._assetInspKindBadge.Text = "[AUDIO]"; }
        if (this._assetInspPathText != null) { this._assetInspPathText.Text = this._inspectedAssetPathUi; }
        if (this._audioMetaText != null) {
            this._audioMetaText.Text = EditorMath.IntToStr(sampleRate) + " Hz | " +
                                       EditorMath.IntToStr(channels) + " ch | " +
                                       this.FloatToStr(durationSec) + "s (" +
                                       EditorMath.IntToStr(frameCount) + " frames)";
        }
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
    }

    public void HostSetGltfInspector(
        string relPath,
        int meshCount, int nodeCount, int matCount, int texCount, int vertCount, int triCount,
        string boundsStr, string meshNamesStr) {
        this._inspectedAssetPathUi = relPath == null ? "" : relPath;
        if (this._assetInspKindBadge != null) { this._assetInspKindBadge.Text = "[glTF]"; }
        if (this._assetInspPathText != null) { this._assetInspPathText.Text = this._inspectedAssetPathUi; }
        if (this._gltfStatsText != null) {
            this._gltfStatsText.Text = "Meshes: " + EditorMath.IntToStr(meshCount) +
                                       " | Nodes: " + EditorMath.IntToStr(nodeCount) +
                                       " | Mats: " + EditorMath.IntToStr(matCount) +
                                       " | Tex: " + EditorMath.IntToStr(texCount) +
                                       "\nVertices: " + EditorMath.IntToStr(vertCount) +
                                       " | Triangles: " + EditorMath.IntToStr(triCount);
        }
        if (this._gltfBoundsText != null) {
            this._gltfBoundsText.Text = "Bounds: " + (boundsStr == null ? "" : boundsStr);
        }
        if (this._gltfMeshNamesText != null) {
            this._gltfMeshNamesText.Text = (meshNamesStr != null && meshNamesStr.Length > 0) ? ("Submeshes: " + meshNamesStr) : "";
        }
    }

    private void ApplyLocalizedAssetInspectorUi() {
        if (this._btnAssetInspBack != null) {
            this.SetDualIconButtonContent(this._btnAssetInspBack, "exit_iso", "BtnBackToEntity", "Entity", "Theme.AccentHover", "Theme.TextSecondary", 11.0f);
            this._btnAssetInspBack.SetToolTip(this.LocText("TipBackToEntity", "Switch Inspector Back to Selected Entity"));
        }
        if (this._btnMatShapeSphere != null) { this._btnMatShapeSphere.SetContent(this.LocText("ShapeSphere", "Sphere")); }
        if (this._btnMatShapeCube != null) { this._btnMatShapeCube.SetContent(this.LocText("ShapeCube", "Cube")); }
        if (this._btnMatShapePlane != null) { this._btnMatShapePlane.SetContent(this.LocText("ShapePlane", "Plane")); }
        if (this._btnMatDoubleSided != null) { this._btnMatDoubleSided.SetContent(this.LocText("FlagDoubleSided", "2-Sided")); }
        if (this._btnMatAlphaBlend != null) { this._btnMatAlphaBlend.SetContent(this.LocText("FlagAlphaBlend", "Alpha")); }
        if (this._btnMatUnlit != null) { this._btnMatUnlit.SetContent(this.LocText("FlagUnlit", "Unlit")); }
        if (this._btnMatOpenGraph != null) { this._btnMatOpenGraph.SetContent(this.LocText("BtnOpenGraph", "Graph")); }
        if (this._btnMatSave != null) {
            this.SetDualIconButtonContent(this._btnMatSave, "save", "BtnSaveMaterial", "Save Material (.amat)", "Theme.Success", "Theme.TextSecondary", 11.5f);
        }
        if (this._btnTexSliceGrid != null) { this._btnTexSliceGrid.SetContent(this.LocText("BtnSliceGrid", "Slice Grid")); }
        if (this._btnTexSliceNine != null) { this._btnTexSliceNine.SetContent(this.LocText("BtnSliceNinePatch", "9-Patch")); }
        if (this._btnTexSaveImport != null) {
            this.SetDualIconButtonContent(this._btnTexSaveImport, "save", "BtnSaveImport", "Write .import", "Theme.Success", "Theme.TextSecondary", 11.5f);
        }
        if (this._btnAudioPlay != null) {
            this.SetDualIconButtonContent(this._btnAudioPlay, "play", "BtnAudioPlay", "Play", "Theme.Success", "Theme.TextSecondary", 11.5f);
        }
        if (this._btnAudioStop != null) {
            this.SetDualIconButtonContent(this._btnAudioStop, "stop", "BtnAudioStop", "Stop", "Theme.Danger", "Theme.TextSecondary", 11.5f);
        }
    }
}
