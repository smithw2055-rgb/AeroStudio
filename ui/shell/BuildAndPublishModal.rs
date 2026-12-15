module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    public Popup BuildPublishPopup;
    public TextBox BuildOutputDirBox;
    public TextBox BuildExeNameBox;
    public TextBox BuildBc1TerrainBox;

    internal Border _buildPublishModalCard;
    internal bool _buildPublishModalOpen = false;
    internal string _bpMode = "player";
    internal string _bpPreset = "release";
    internal bool _bpSingleFile = false;
    internal bool _bpCompileExe = true;

    internal string _bpProjectName = "AeroGame";
    internal string _bpStartupScene = "";
    internal string _bpStartupXaml = "";
    internal int _bpReachableCount = 0;
    internal int _bpErrorCount = 0;
    internal int _bpWarnCount = 0;

    internal bool _bpHasResult = false;
    internal bool _bpResultOk = false;
    internal string _bpResultSummary = "";
    internal string _bpResultOutDir = "";
    internal string _bpResultExePath = "";

    private TextBlock _bpTitleText;
    private TextBlock _bpProjectBadgeText;
    private Border _bpCardPlayer;
    private Border _bpCardAot;
    private Button _bpBtnSelectPlayer;
    private Button _bpBtnSelectAot;
    private TextBlock _bpPlayerDescText;
    private TextBlock _bpAotDescText;
    private Button _bpBtnSingleFileToggle;
    private Button _bpBtnCompileExeToggle;

    private TextBlock _bpPresetLabelText;
    private Button _bpBtnPresetDebug;
    private Button _bpBtnPresetProfile;
    private Button _bpBtnPresetRelease;

    private TextBlock _bpSceneKeyText;
    private TextBlock _bpSceneValText;
    private TextBlock _bpXamlKeyText;
    private TextBlock _bpXamlValText;
    private Border _bpHealthPill;
    private TextBlock _bpHealthText;
    private Button _bpBtnRescan;

    private TextBlock _bpOutDirLabelText;
    private TextBlock _bpExeNameLabelText;
    private TextBlock _bpBc1LabelText;

    private Border _bpResultBanner;
    private TextBlock _bpResultText;
    private Button _bpBtnOpenOutFolder;
    private Button _bpBtnLaunchBuild;

    private TextBlock _bpFooterHintText;
    private Button _bpBtnCancel;
    private Button _bpBtnBuildNow;

    internal string BpLoc(string key, string enFallback, string zhFallback) {
        string found = this.LocText(key, "");
        if (found != null && found.Length > 0) {
            return found;
        }
        if (this.ActiveLanguageCode == "zh") {
            return zhFallback;
        }
        return enFallback;
    }

    internal void BuildBuildAndPublishModal() {
        var self = this;
        this._buildPublishModalOpen = false;
        this._bpMode = "player";
        this._bpPreset = "release";
        this._bpSingleFile = false;
        this._bpCompileExe = true;
        this._bpProjectName = "AeroGame";
        this._bpStartupScene = "";
        this._bpStartupXaml = "";
        this._bpReachableCount = 0;
        this._bpErrorCount = 0;
        this._bpWarnCount = 0;
        this._bpHasResult = false;
        this._bpResultOk = false;
        this._bpResultSummary = "";
        this._bpResultOutDir = "";
        this._bpResultExePath = "";
        this.BuildPublishPopup = this.MakeModalPopupCompatShim();

        this._buildPublishModalCard = new Border();
        this.BindThemeBackground(this._buildPublishModalCard, "Theme.BgCard");
        this.BindThemeBorder(this._buildPublishModalCard, "Theme.BorderFocus");
        this._buildPublishModalCard.BorderThickness = new Thickness(1.5f);
        this._buildPublishModalCard.CornerRadius = new CornerRadius(8.0f);
        this._buildPublishModalCard.Padding = new Thickness(16.0f);
        this._buildPublishModalCard.Width = 660.0f;

        var layout = new StackPanel();
        layout.Orientation = Orientation.Vertical;
        layout.Spacing = 12.0f;

        // 1. Modal Header Row
        var hdrGrid = new Grid();
        hdrGrid.SetColumnDefinitions("Auto,*,Auto,Auto");
        hdrGrid.ColumnSpacing = 8.0f;

        Path hdrIcon = this.MakeVectorIcon("package_export", 16.0f, "Theme.AccentHover");
        UIElement.SetGridColumn(hdrIcon, 0);

        this._bpTitleText = new TextBlock("");
        this._bpTitleText.FontSize = 14.0f;
        this._bpTitleText.FontWeight = "Bold";
        this._bpTitleText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._bpTitleText, "Theme.TextPrimary");
        UIElement.SetGridColumn(this._bpTitleText, 1);

        var projPill = new Border();
        projPill.CornerRadius = new CornerRadius(4.0f);
        projPill.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        projPill.BorderThickness = new Thickness(1.0f);
        projPill.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(projPill, "Theme.BgToolbarGroup");
        this.BindThemeBorder(projPill, "Theme.BorderSubtle");
        this._bpProjectBadgeText = new TextBlock(this._bpProjectName);
        this._bpProjectBadgeText.FontSize = 10.5f;
        this._bpProjectBadgeText.FontWeight = "SemiBold";
        this.BindThemeForeground(this._bpProjectBadgeText, "Theme.AccentHover");
        projPill.Child = this._bpProjectBadgeText;
        UIElement.SetGridColumn(projPill, 2);

        Button closeBtn = this.MakeIconCloseButton("Close (Esc)");
        closeBtn.Click += (object s, RoutedEventArgs e) => { self.HostCloseBuildPublishModal(); };
        UIElement.SetGridColumn(closeBtn, 3);

        hdrGrid.AddChild(hdrIcon);
        hdrGrid.AddChild(this._bpTitleText);
        hdrGrid.AddChild(projPill);
        hdrGrid.AddChild(closeBtn);
        layout.AddChild(hdrGrid);

        // 2. Dual Pipeline Mode Selector Cards
        var modeGrid = new Grid();
        modeGrid.SetColumnDefinitions("*,*");
        modeGrid.ColumnSpacing = 10.0f;

        // Left Card: Fast Player Bundle
        this._bpCardPlayer = new Border();
        this._bpCardPlayer.CornerRadius = new CornerRadius(6.0f);
        this._bpCardPlayer.BorderThickness = new Thickness(1.5f);
        this._bpCardPlayer.Padding = new Thickness(12.0f, 10.0f, 12.0f, 10.0f);
        UIElement.SetGridColumn(this._bpCardPlayer, 0);

        var playerStack = new StackPanel();
        playerStack.Orientation = Orientation.Vertical;
        playerStack.Spacing = 6.0f;

        this._bpBtnSelectPlayer = new Button();
        this._bpBtnSelectPlayer.Height = 26.0f;
        this._bpBtnSelectPlayer.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._bpBtnSelectPlayer.HorizontalContentAlignment = HorizontalAlignment.Left;
        this._bpBtnSelectPlayer.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        this._bpBtnSelectPlayer.CornerRadius = new CornerRadius(4.0f);
        this._bpBtnSelectPlayer.BorderThickness = new Thickness(0.0f);
        this.MarkButtonLocalChrome(this._bpBtnSelectPlayer);
        this._bpBtnSelectPlayer.Click += (object s, RoutedEventArgs e) => {
            self._bpMode = "player";
            self.SyncBuildPublishVisuals();
        };

        this._bpPlayerDescText = new TextBlock("");
        this._bpPlayerDescText.FontSize = 10.5f;
        this._bpPlayerDescText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._bpPlayerDescText, "Theme.TextMuted");

        this._bpBtnSingleFileToggle = this.MakeTinyButton("", "", "Theme.BgInput", "Theme.TextSecondary", "");
        this._bpBtnSingleFileToggle.HorizontalAlignment = HorizontalAlignment.Left;
        this._bpBtnSingleFileToggle.Click += (object s, RoutedEventArgs e) => {
            self._bpMode = "player";
            self._bpSingleFile = !self._bpSingleFile;
            self.SyncBuildPublishVisuals();
        };

        playerStack.AddChild(this._bpBtnSelectPlayer);
        playerStack.AddChild(this._bpPlayerDescText);
        playerStack.AddChild(this._bpBtnSingleFileToggle);
        this._bpCardPlayer.Child = playerStack;

        // Right Card: Native C++17 /GR- AOT Shipping
        this._bpCardAot = new Border();
        this._bpCardAot.CornerRadius = new CornerRadius(6.0f);
        this._bpCardAot.BorderThickness = new Thickness(1.5f);
        this._bpCardAot.Padding = new Thickness(12.0f, 10.0f, 12.0f, 10.0f);
        UIElement.SetGridColumn(this._bpCardAot, 1);

        var aotStack = new StackPanel();
        aotStack.Orientation = Orientation.Vertical;
        aotStack.Spacing = 6.0f;

        this._bpBtnSelectAot = new Button();
        this._bpBtnSelectAot.Height = 26.0f;
        this._bpBtnSelectAot.HorizontalAlignment = HorizontalAlignment.Stretch;
        this._bpBtnSelectAot.HorizontalContentAlignment = HorizontalAlignment.Left;
        this._bpBtnSelectAot.Padding = new Thickness(6.0f, 2.0f, 6.0f, 2.0f);
        this._bpBtnSelectAot.CornerRadius = new CornerRadius(4.0f);
        this._bpBtnSelectAot.BorderThickness = new Thickness(0.0f);
        this.MarkButtonLocalChrome(this._bpBtnSelectAot);
        this._bpBtnSelectAot.Click += (object s, RoutedEventArgs e) => {
            self._bpMode = "aot";
            self.SyncBuildPublishVisuals();
        };

        this._bpAotDescText = new TextBlock("");
        this._bpAotDescText.FontSize = 10.5f;
        this._bpAotDescText.TextWrapping = TextWrapping.Wrap;
        this.BindThemeForeground(this._bpAotDescText, "Theme.TextMuted");

        this._bpBtnCompileExeToggle = this.MakeTinyButton("", "", "Theme.BgInput", "Theme.TextSecondary", "");
        this._bpBtnCompileExeToggle.HorizontalAlignment = HorizontalAlignment.Left;
        this._bpBtnCompileExeToggle.Click += (object s, RoutedEventArgs e) => {
            self._bpMode = "aot";
            self._bpCompileExe = !self._bpCompileExe;
            self.SyncBuildPublishVisuals();
        };

        aotStack.AddChild(this._bpBtnSelectAot);
        aotStack.AddChild(this._bpAotDescText);
        aotStack.AddChild(this._bpBtnCompileExeToggle);
        this._bpCardAot.Child = aotStack;

        modeGrid.AddChild(this._bpCardPlayer);
        modeGrid.AddChild(this._bpCardAot);
        layout.AddChild(modeGrid);

        // 3. Preset + Entry Scene/XAML + Pre-Flight Validator Health Card
        var preflightCard = new Border();
        preflightCard.CornerRadius = new CornerRadius(6.0f);
        preflightCard.BorderThickness = new Thickness(1.0f);
        preflightCard.Padding = new Thickness(12.0f, 9.0f, 12.0f, 9.0f);
        this.BindThemeBackground(preflightCard, "Theme.BgPanel");
        this.BindThemeBorder(preflightCard, "Theme.Border");

        var pfStack = new StackPanel();
        pfStack.Orientation = Orientation.Vertical;
        pfStack.Spacing = 8.0f;

        // Preset & Health Row
        var presetRow = new Grid();
        presetRow.SetColumnDefinitions("Auto,Auto,*,Auto,Auto");
        presetRow.ColumnSpacing = 8.0f;

        this._bpPresetLabelText = new TextBlock("");
        this._bpPresetLabelText.FontSize = 11.0f;
        this._bpPresetLabelText.FontWeight = "SemiBold";
        this._bpPresetLabelText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._bpPresetLabelText, "Theme.TextSecondary");
        UIElement.SetGridColumn(this._bpPresetLabelText, 0);

        var presetPod = new Border();
        presetPod.CornerRadius = new CornerRadius(4.0f);
        presetPod.Padding = new Thickness(2.0f);
        presetPod.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(presetPod, "Theme.BgToolbarGroup");
        this.BindThemeBorder(presetPod, "Theme.BorderSubtle");
        UIElement.SetGridColumn(presetPod, 1);

        var presetBtns = new StackPanel();
        presetBtns.Orientation = Orientation.Horizontal;
        presetBtns.Spacing = 2.0f;
        this._bpBtnPresetDebug = this.MakeTinyButton("Debug", "", "Theme.Transparent", "Theme.TextSecondary", "");
        this._bpBtnPresetDebug.BorderThickness = new Thickness(0.0f);
        this._bpBtnPresetDebug.Click += (object s, RoutedEventArgs e) => { self._bpPreset = "debug"; self.SyncBuildPublishVisuals(); };
        this._bpBtnPresetProfile = this.MakeTinyButton("Profile", "", "Theme.Transparent", "Theme.TextSecondary", "");
        this._bpBtnPresetProfile.BorderThickness = new Thickness(0.0f);
        this._bpBtnPresetProfile.Click += (object s, RoutedEventArgs e) => { self._bpPreset = "profile"; self.SyncBuildPublishVisuals(); };
        this._bpBtnPresetRelease = this.MakeTinyButton("Release", "", "Theme.Accent", "Theme.TextOnAccent", "");
        this._bpBtnPresetRelease.BorderThickness = new Thickness(0.0f);
        this._bpBtnPresetRelease.Click += (object s, RoutedEventArgs e) => { self._bpPreset = "release"; self.SyncBuildPublishVisuals(); };
        presetBtns.AddChild(this._bpBtnPresetDebug);
        presetBtns.AddChild(this._bpBtnPresetProfile);
        presetBtns.AddChild(this._bpBtnPresetRelease);
        presetPod.Child = presetBtns;

        this._bpHealthPill = new Border();
        this._bpHealthPill.CornerRadius = new CornerRadius(10.0f);
        this._bpHealthPill.Padding = new Thickness(8.0f, 2.0f, 8.0f, 2.0f);
        this._bpHealthPill.BorderThickness = new Thickness(1.0f);
        this._bpHealthPill.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._bpHealthPill, 3);
        this._bpHealthText = new TextBlock("");
        this._bpHealthText.FontSize = 10.5f;
        this._bpHealthText.FontWeight = "SemiBold";
        this._bpHealthPill.Child = this._bpHealthText;

        this._bpBtnRescan = this.MakeTinyButton("Scan", "Run Project Validator", "Theme.BgInput", "Theme.TextSecondary", "");
        UIElement.SetGridColumn(this._bpBtnRescan, 4);
        this._bpBtnRescan.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("open_build_publish_modal", "");
        };

        presetRow.AddChild(this._bpPresetLabelText);
        presetRow.AddChild(presetPod);
        presetRow.AddChild(this._bpHealthPill);
        presetRow.AddChild(this._bpBtnRescan);
        pfStack.AddChild(presetRow);

        // Startup Scene & Startup HUD XAML Summary Grid
        var entryGrid = new Grid();
        entryGrid.SetColumnDefinitions("*,*");
        entryGrid.ColumnSpacing = 12.0f;

        var sceneRow = new StackPanel();
        sceneRow.Orientation = Orientation.Horizontal;
        sceneRow.Spacing = 6.0f;
        UIElement.SetGridColumn(sceneRow, 0);
        var sceneDot = new Border();
        sceneDot.Width = 7.0f; sceneDot.Height = 7.0f; sceneDot.CornerRadius = new CornerRadius(3.5f);
        sceneDot.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(sceneDot, "Theme.BadgeScene");
        this._bpSceneKeyText = new TextBlock("");
        this._bpSceneKeyText.FontSize = 10.5f;
        this._bpSceneKeyText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._bpSceneKeyText, "Theme.TextMuted");
        this._bpSceneValText = new TextBlock("");
        this._bpSceneValText.FontSize = 10.5f;
        this._bpSceneValText.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
        this._bpSceneValText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._bpSceneValText, "Theme.TextPrimary");
        sceneRow.AddChild(sceneDot);
        sceneRow.AddChild(this._bpSceneKeyText);
        sceneRow.AddChild(this._bpSceneValText);

        var xamlRow = new StackPanel();
        xamlRow.Orientation = Orientation.Horizontal;
        xamlRow.Spacing = 6.0f;
        UIElement.SetGridColumn(xamlRow, 1);
        var xamlDot = new Border();
        xamlDot.Width = 7.0f; xamlDot.Height = 7.0f; xamlDot.CornerRadius = new CornerRadius(3.5f);
        xamlDot.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeBackground(xamlDot, "Theme.BadgeXaml");
        this._bpXamlKeyText = new TextBlock("");
        this._bpXamlKeyText.FontSize = 10.5f;
        this._bpXamlKeyText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._bpXamlKeyText, "Theme.TextMuted");
        this._bpXamlValText = new TextBlock("");
        this._bpXamlValText.FontSize = 10.5f;
        this._bpXamlValText.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
        this._bpXamlValText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._bpXamlValText, "Theme.TextPrimary");
        xamlRow.AddChild(xamlDot);
        xamlRow.AddChild(this._bpXamlKeyText);
        xamlRow.AddChild(this._bpXamlValText);

        entryGrid.AddChild(sceneRow);
        entryGrid.AddChild(xamlRow);
        pfStack.AddChild(entryGrid);
        preflightCard.Child = pfStack;
        layout.AddChild(preflightCard);

        // 4. Editable Output Directory & Executable Name Form
        var formGrid = new Grid();
        formGrid.SetColumnDefinitions("140,*");
        formGrid.SetRowDefinitions("28,28,28");
        formGrid.ColumnSpacing = 10.0f;
        formGrid.RowSpacing = 6.0f;

        this._bpOutDirLabelText = new TextBlock("");
        this._bpOutDirLabelText.FontSize = 11.0f;
        this._bpOutDirLabelText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._bpOutDirLabelText, "Theme.TextSecondary");
        UIElement.SetGridRow(this._bpOutDirLabelText, 0);
        UIElement.SetGridColumn(this._bpOutDirLabelText, 0);

        this.BuildOutputDirBox = new TextBox();
        this.StyleStudioTextBox(this.BuildOutputDirBox);
        this.BuildOutputDirBox.Text = "build_export";
        this.BuildOutputDirBox.Height = 25.0f;
        this.BuildOutputDirBox.FontSize = 11.0f;
        this.BuildOutputDirBox.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
        UIElement.SetGridRow(this.BuildOutputDirBox, 0);
        UIElement.SetGridColumn(this.BuildOutputDirBox, 1);

        this._bpExeNameLabelText = new TextBlock("");
        this._bpExeNameLabelText.FontSize = 11.0f;
        this._bpExeNameLabelText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._bpExeNameLabelText, "Theme.TextSecondary");
        UIElement.SetGridRow(this._bpExeNameLabelText, 1);
        UIElement.SetGridColumn(this._bpExeNameLabelText, 0);

        this.BuildExeNameBox = new TextBox();
        this.StyleStudioTextBox(this.BuildExeNameBox);
        this.BuildExeNameBox.Text = "AeroGame.exe";
        this.BuildExeNameBox.Height = 25.0f;
        this.BuildExeNameBox.FontSize = 11.0f;
        this.BuildExeNameBox.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
        UIElement.SetGridRow(this.BuildExeNameBox, 1);
        UIElement.SetGridColumn(this.BuildExeNameBox, 1);

        this._bpBc1LabelText = new TextBlock("");
        this._bpBc1LabelText.FontSize = 11.0f;
        this._bpBc1LabelText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._bpBc1LabelText, "Theme.TextSecondary");
        UIElement.SetGridRow(this._bpBc1LabelText, 2);
        UIElement.SetGridColumn(this._bpBc1LabelText, 0);

        this.BuildBc1TerrainBox = new TextBox();
        this.StyleStudioTextBox(this.BuildBc1TerrainBox);
        this.BuildBc1TerrainBox.Text = "";
        this.BuildBc1TerrainBox.Height = 25.0f;
        this.BuildBc1TerrainBox.FontSize = 11.0f;
        this.BuildBc1TerrainBox.FontFamily = "JetBrains Mono, Cascadia Code, Consolas, Microsoft YaHei UI, Segoe UI";
        UIElement.SetGridRow(this.BuildBc1TerrainBox, 2);
        UIElement.SetGridColumn(this.BuildBc1TerrainBox, 1);

        formGrid.AddChild(this._bpOutDirLabelText);
        formGrid.AddChild(this.BuildOutputDirBox);
        formGrid.AddChild(this._bpExeNameLabelText);
        formGrid.AddChild(this.BuildExeNameBox);
        formGrid.AddChild(this._bpBc1LabelText);
        formGrid.AddChild(this.BuildBc1TerrainBox);
        layout.AddChild(formGrid);

        // 5. Build Result Banner (Shown after Build completes)
        this._bpResultBanner = new Border();
        this._bpResultBanner.CornerRadius = new CornerRadius(6.0f);
        this._bpResultBanner.BorderThickness = new Thickness(1.0f);
        this._bpResultBanner.Padding = new Thickness(10.0f, 8.0f, 10.0f, 8.0f);
        this._bpResultBanner.Visibility = Visibility.Collapsed;

        var resGrid = new Grid();
        resGrid.SetColumnDefinitions("*,Auto,Auto");
        resGrid.ColumnSpacing = 6.0f;

        this._bpResultText = new TextBlock("");
        this._bpResultText.FontSize = 11.0f;
        this._bpResultText.TextWrapping = TextWrapping.Wrap;
        this._bpResultText.VerticalAlignment = VerticalAlignment.Center;
        UIElement.SetGridColumn(this._bpResultText, 0);

        this._bpBtnOpenOutFolder = this.MakeMiniButton("", "", "Theme.BgInput", "Theme.TextSecondary", "");
        UIElement.SetGridColumn(this._bpBtnOpenOutFolder, 1);
        this._bpBtnOpenOutFolder.Click += (object s, RoutedEventArgs e) => {
            string outDir = (self._bpResultOutDir != null && self._bpResultOutDir.Length > 0)
                ? self._bpResultOutDir
                : (self.BuildOutputDirBox != null && self.BuildOutputDirBox.Text != null ? self.BuildOutputDirBox.Text.Trim() : "");
            string enc = self.EncodePayloadPair("assetPath", outDir) + self.EncodePayloadPair("extra.outDir", outDir);
            self.DispatchCommand("open_build_output_dir", enc);
        };

        this._bpBtnLaunchBuild = this.MakeMiniButton("", "", "Theme.Success", "Theme.TextOnAccent", "");
        UIElement.SetGridColumn(this._bpBtnLaunchBuild, 2);
        this._bpBtnLaunchBuild.Click += (object s, RoutedEventArgs e) => {
            string exeP = self._bpResultExePath == null ? "" : self._bpResultExePath;
            string enc = self.EncodePayloadPair("assetPath", exeP) + self.EncodePayloadPair("extra.exePath", exeP);
            self.DispatchCommand("launch_built_game", enc);
        };

        resGrid.AddChild(this._bpResultText);
        resGrid.AddChild(this._bpBtnOpenOutFolder);
        resGrid.AddChild(this._bpBtnLaunchBuild);
        this._bpResultBanner.Child = resGrid;
        layout.AddChild(this._bpResultBanner);

        // 6. Footer Action Bar
        var footGrid = new Grid();
        footGrid.SetColumnDefinitions("*,Auto,Auto");
        footGrid.ColumnSpacing = 8.0f;

        this._bpFooterHintText = new TextBlock("");
        this._bpFooterHintText.FontSize = 10.5f;
        this._bpFooterHintText.VerticalAlignment = VerticalAlignment.Center;
        this.BindThemeForeground(this._bpFooterHintText, "Theme.TextMuted");
        UIElement.SetGridColumn(this._bpFooterHintText, 0);

        this._bpBtnCancel = this.MakeMiniButton("", "", "Theme.BgInput", "Theme.TextSecondary", "");
        this._bpBtnCancel.Height = 28.0f;
        this._bpBtnCancel.Padding = new Thickness(12.0f, 2.0f, 12.0f, 2.0f);
        UIElement.SetGridColumn(this._bpBtnCancel, 1);
        this._bpBtnCancel.Click += (object s, RoutedEventArgs e) => {
            self.HostCloseBuildPublishModal();
        };

        this._bpBtnBuildNow = this.MakeMiniButton("", "", "Theme.Accent", "Theme.TextOnAccent", "");
        this._bpBtnBuildNow.Height = 28.0f;
        this._bpBtnBuildNow.Padding = new Thickness(14.0f, 2.0f, 14.0f, 2.0f);
        this.BindThemeBorder(this._bpBtnBuildNow, "Theme.BorderFocus");
        UIElement.SetGridColumn(this._bpBtnBuildNow, 2);
        this._bpBtnBuildNow.Click += (object s, RoutedEventArgs e) => {
            self.TriggerExecuteBuildPublish();
        };

        footGrid.AddChild(this._bpFooterHintText);
        footGrid.AddChild(this._bpBtnCancel);
        footGrid.AddChild(this._bpBtnBuildNow);
        layout.AddChild(footGrid);

        this._buildPublishModalCard.Child = layout;
        this.SyncBuildPublishVisuals();
    }

    public void TriggerExecuteBuildPublish() {
        string outDir = (this.BuildOutputDirBox != null && this.BuildOutputDirBox.Text != null)
            ? this.BuildOutputDirBox.Text.Trim()
            : "build_export";
        string exeName = (this.BuildExeNameBox != null && this.BuildExeNameBox.Text != null)
            ? this.BuildExeNameBox.Text.Trim()
            : "AeroGame.exe";
        string bc1 = (this.BuildBc1TerrainBox != null && this.BuildBc1TerrainBox.Text != null)
            ? this.BuildBc1TerrainBox.Text.Trim() : "";
        string payload =
            this.EncodePayloadPair("extra.d3d11Bc1Terrain", bc1) +
            this.EncodePayloadPair("extra.mode", this._bpMode) +
            this.EncodePayloadPair("extra.preset", this._bpPreset) +
            this.EncodePayloadPair("extra.outDir", outDir) +
            this.EncodePayloadPair("extra.exeName", exeName) +
            this.EncodePayloadPair("extra.singleFile", this._bpSingleFile ? "1" : "0") +
            this.EncodePayloadPair("extra.buildExe", this._bpCompileExe ? "1" : "0");
        this.DispatchCommand("execute_build_publish", payload);
    }

    public void HostRequestOpenBuildPublishModal() {
        this.DispatchCommand("open_build_publish_modal", "");
        this.HostOpenBuildPublishModal();
    }

    public void HostOpenBuildPublishModal() {
        if (this._buildPublishModalCard == null) {
            this.BuildBuildAndPublishModal();
        }
        if (!this._buildPublishModalOpen && this.BuildBc1TerrainBox != null) {
            this.BuildBc1TerrainBox.Text = "";
        }
        this._buildPublishModalOpen = true;
        this.SyncBuildPublishVisuals();
        this.ShowStudioModal("build_publish", this._buildPublishModalCard, this.BuildPublishPopup, true);
    }

    public void HostCloseBuildPublishModal() {
        this._buildPublishModalOpen = false;
        this.CloseStudioModal("build_publish");
    }

    public bool IsBuildPublishModalOpen() {
        return this._buildPublishModalOpen &&
               this.ModalScrimLayer != null &&
               this.ModalScrimLayer.Visibility == Visibility.Visible &&
               this._activeStudioModalId == "build_publish";
    }

    public void HostSetBuildPublishState(
        string projectName,
        string startupScene,
        string startupXaml,
        string defaultOutDir,
        string defaultExeName,
        int reachableCount,
        int errorCount,
        int warnCount) {
        this._bpProjectName = (projectName != null && projectName.Length > 0) ? projectName : "AeroGame";
        this._bpStartupScene = startupScene == null ? "" : startupScene;
        this._bpStartupXaml = startupXaml == null ? "" : startupXaml;
        this._bpReachableCount = reachableCount >= 0 ? reachableCount : 0;
        this._bpErrorCount = errorCount >= 0 ? errorCount : 0;
        this._bpWarnCount = warnCount >= 0 ? warnCount : 0;
        if (this.BuildOutputDirBox != null && defaultOutDir != null && defaultOutDir.Length > 0) {
            this.BuildOutputDirBox.Text = defaultOutDir;
        }
        if (this.BuildExeNameBox != null && defaultExeName != null && defaultExeName.Length > 0) {
            this.BuildExeNameBox.Text = defaultExeName;
        }
        this.SyncBuildPublishVisuals();
    }

    public void HostSetBuildPublishResult(bool ok, string summaryText, string outputDir, string exePath) {
        this._bpHasResult = true;
        this._bpResultOk = ok;
        this._bpResultSummary = summaryText == null ? "" : summaryText;
        this._bpResultOutDir = outputDir == null ? "" : outputDir;
        this._bpResultExePath = exePath == null ? "" : exePath;
        this.SyncBuildPublishVisuals();
    }

    public void RefreshBuildAndPublishModalLocalization() {
        this.SyncBuildPublishVisuals();
    }

    internal void SyncBuildPublishVisuals() {
        if (this._buildPublishModalCard == null) { return; }

        bool isPlayer = (this._bpMode != "aot");
        if (this._bpTitleText != null) {
            this._bpTitleText.Text = this.BpLoc("BuildPublishTitle", "Build & Publish Center", "构建与发布中心");
        }
        if (this._bpProjectBadgeText != null) {
            this._bpProjectBadgeText.Text = this._bpProjectName;
        }

        // Mode Cards
        this.BindThemeBackground(this._bpCardPlayer, isPlayer ? "Theme.BgSurface" : "Theme.BgPanel");
        this.BindThemeBorder(this._bpCardPlayer, isPlayer ? "Theme.BorderFocus" : "Theme.Border");
        this.BindThemeBackground(this._bpCardAot, !isPlayer ? "Theme.BgSurface" : "Theme.BgPanel");
        this.BindThemeBorder(this._bpCardAot, !isPlayer ? "Theme.BorderFocus" : "Theme.Border");

        if (this._bpBtnSelectPlayer != null) {
            this.BindThemeBackground(this._bpBtnSelectPlayer, isPlayer ? "Theme.AccentSubtle" : "Theme.Transparent");
            this.SetIconChipContent(
                this._bpBtnSelectPlayer,
                "play",
                this.BpLoc("BuildModePlayer", "Fast Player Bundle (<2s)", "快速运行包 (<2s 免编译器)"),
                "Theme.Success",
                isPlayer ? "Theme.TextPrimary" : "Theme.TextSecondary",
                12.5f);
        }
        if (this._bpPlayerDescText != null) {
            this._bpPlayerDescText.Text = this.BpLoc(
                "BuildModePlayerDesc",
                "Instant aero_player.exe + cooked .aeropak bundle for rapid playtesting.",
                "捆绑预编译 aero_player.exe 与 .aeropak 资源包，秒级导出独立可运行目录。");
        }
        if (this._bpBtnSingleFileToggle != null) {
            string sfLabel = this.BpLoc("BuildSingleFileExe", "Single-File EXE", "合并单文件 EXE");
            this.BindThemeBackground(this._bpBtnSingleFileToggle, this._bpSingleFile ? "Theme.Accent" : "Theme.BgInput");
            this.SetIconChipContent(
                this._bpBtnSingleFileToggle,
                this._bpSingleFile ? "check" : "file",
                sfLabel,
                this._bpSingleFile ? "Theme.TextOnAccent" : "Theme.TextMuted",
                this._bpSingleFile ? "Theme.TextOnAccent" : "Theme.TextSecondary",
                11.0f);
        }

        if (this._bpBtnSelectAot != null) {
            this.BindThemeBackground(this._bpBtnSelectAot, !isPlayer ? "Theme.AccentSubtle" : "Theme.Transparent");
            this.SetIconChipContent(
                this._bpBtnSelectAot,
                "compile",
                this.BpLoc("BuildModeNativeAot", "Native C++17 /GR- AOT Shipping", "原生 C++17 /GR- AOT 正式发行"),
                "Theme.Purple",
                !isPlayer ? "Theme.TextPrimary" : "Theme.TextSecondary",
                12.5f);
        }
        if (this._bpAotDescText != null) {
            this._bpAotDescText.Text = this.BpLoc(
                "BuildModeAotDesc",
                "Reachable asset pruning + MIR dead-code elimination + zero-RTTI C++17 build.",
                "执行可达资产剪枝、MIR 死代码消除与零 RTTI 原生 C++17 发行级编译。");
        }
        if (this._bpBtnCompileExeToggle != null) {
            string cxLabel = this.BpLoc("BuildCompileExeCmake", "Compile EXE via CMake", "调用 CMake 编译原生 EXE");
            this.BindThemeBackground(this._bpBtnCompileExeToggle, this._bpCompileExe ? "Theme.Accent" : "Theme.BgInput");
            this.SetIconChipContent(
                this._bpBtnCompileExeToggle,
                this._bpCompileExe ? "check" : "compile",
                cxLabel,
                this._bpCompileExe ? "Theme.TextOnAccent" : "Theme.TextMuted",
                this._bpCompileExe ? "Theme.TextOnAccent" : "Theme.TextSecondary",
                11.0f);
        }

        // Preset buttons
        if (this._bpPresetLabelText != null) {
            this._bpPresetLabelText.Text = this.BpLoc("BuildPreset", "Preset:", "构建配置:");
        }
        if (this._bpBtnPresetDebug != null) {
            this._bpBtnPresetDebug.SetContent(this.BpLoc("BuildPresetDebug", "Debug", "调试"));
        }
        if (this._bpBtnPresetProfile != null) {
            this._bpBtnPresetProfile.SetContent(this.BpLoc("BuildPresetProfile", "Profile", "剖析"));
        }
        if (this._bpBtnPresetRelease != null) {
            this._bpBtnPresetRelease.SetContent(this.BpLoc("BuildPresetRelease", "Release", "发行"));
        }
        bool isDbg = (this._bpPreset == "debug");
        bool isProf = (this._bpPreset == "profile");
        bool isRel = (!isDbg && !isProf);
        this.BindThemeBackground(this._bpBtnPresetDebug, isDbg ? "Theme.Accent" : "Theme.Transparent");
        this.BindThemeForeground(this._bpBtnPresetDebug, isDbg ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.BindThemeBackground(this._bpBtnPresetProfile, isProf ? "Theme.Accent" : "Theme.Transparent");
        this.BindThemeForeground(this._bpBtnPresetProfile, isProf ? "Theme.TextOnAccent" : "Theme.TextSecondary");
        this.BindThemeBackground(this._bpBtnPresetRelease, isRel ? "Theme.Accent" : "Theme.Transparent");
        this.BindThemeForeground(this._bpBtnPresetRelease, isRel ? "Theme.TextOnAccent" : "Theme.TextSecondary");

        // Entry Scene / XAML & Health Pill
        string noneTxt = this.BpLoc("BuildNoneEntry", "(None)", "(未配置)");
        if (this._bpSceneKeyText != null) {
            this._bpSceneKeyText.Text = this.BpLoc("BuildStartupScene", "Entry Scene:", "入口场景:");
        }
        if (this._bpSceneValText != null) {
            this._bpSceneValText.Text = (this._bpStartupScene != null && this._bpStartupScene.Length > 0) ? this._bpStartupScene : noneTxt;
        }
        if (this._bpXamlKeyText != null) {
            this._bpXamlKeyText.Text = this.BpLoc("BuildStartupXaml", "Startup HUD:", "入口界面:");
        }
        if (this._bpXamlValText != null) {
            this._bpXamlValText.Text = (this._bpStartupXaml != null && this._bpStartupXaml.Length > 0) ? this._bpStartupXaml : noneTxt;
        }

        if (this._bpHealthPill != null && this._bpHealthText != null) {
            string reachLbl = EditorMath.IntToStr(this._bpReachableCount) + " " +
                this.BpLoc("BuildReachableAssets", "Assets", "可达资产");
            if (this._bpErrorCount > 0) {
                this.BindThemeBackground(this._bpHealthPill, "Theme.BgInput");
                this.BindThemeBorder(this._bpHealthPill, "Theme.Danger");
                this.BindThemeForeground(this._bpHealthText, "Theme.Danger");
                this._bpHealthText.Text = "● " + EditorMath.IntToStr(this._bpErrorCount) + " " +
                    this.BpLoc("FilterErrors", "Errors", "错误") + " · " + reachLbl;
            } else if (this._bpWarnCount > 0) {
                this.BindThemeBackground(this._bpHealthPill, "Theme.BgInput");
                this.BindThemeBorder(this._bpHealthPill, "Theme.Warning");
                this.BindThemeForeground(this._bpHealthText, "Theme.Warning");
                this._bpHealthText.Text = "▲ " + EditorMath.IntToStr(this._bpWarnCount) + " " +
                    this.BpLoc("FilterWarnings", "Warnings", "警告") + " · " + reachLbl;
            } else {
                this.BindThemeBackground(this._bpHealthPill, "Theme.BgInput");
                this.BindThemeBorder(this._bpHealthPill, "Theme.Success");
                this.BindThemeForeground(this._bpHealthText, "Theme.Success");
                this._bpHealthText.Text = "● " + this.BpLoc("BuildValidatorReady", "Ready", "校验通过") + " · " + reachLbl;
            }
        }
        if (this._bpBtnRescan != null) {
            this.SetIconChipContent(
                this._bpBtnRescan,
                "search_scan",
                this.BpLoc("BtnScanShort", "Scan", "扫描"),
                "Theme.AccentHover",
                "Theme.TextSecondary",
                11.0f);
        }

        // Form labels
        if (this._bpOutDirLabelText != null) {
            this._bpOutDirLabelText.Text = this.BpLoc("BuildOutputDir", "Output Directory:", "输出目录:");
        }
        if (this._bpBc1LabelText != null) {
            this._bpBc1LabelText.Text = this.BpLoc("BuildBc1Terrain", "BC1 Terrain PNG (opt.):", "BC1 地形 PNG (可选):");
        }
        if (this._bpExeNameLabelText != null) {
            this._bpExeNameLabelText.Text = this.BpLoc("BuildExeName", "Executable Name:", "可执行文件名:");
        }

        // Result Banner
        if (this._bpResultBanner != null) {
            this._bpResultBanner.Visibility = this._bpHasResult ? Visibility.Visible : Visibility.Collapsed;
            this.BindThemeBackground(this._bpResultBanner, "Theme.BgPanel");
            this.BindThemeBorder(this._bpResultBanner, this._bpResultOk ? "Theme.Success" : "Theme.Danger");
            if (this._bpResultText != null) {
                this._bpResultText.Text = (this._bpResultOk ? "✓ " : "✕ ") + this._bpResultSummary;
                this.BindThemeForeground(this._bpResultText, this._bpResultOk ? "Theme.Success" : "Theme.Danger");
            }
            if (this._bpBtnOpenOutFolder != null) {
                this.SetIconChipContent(
                    this._bpBtnOpenOutFolder,
                    "folder",
                    this.BpLoc("BuildOpenFolder", "Open Output Folder", "打开输出目录"),
                    "Theme.AccentHover",
                    "Theme.TextSecondary",
                    11.5f);
            }
            if (this._bpBtnLaunchBuild != null) {
                this._bpBtnLaunchBuild.Visibility = (this._bpResultOk && this._bpResultExePath != null && this._bpResultExePath.Length > 0)
                    ? Visibility.Visible
                    : Visibility.Collapsed;
                this.SetIconChipContent(
                    this._bpBtnLaunchBuild,
                    "play",
                    this.BpLoc("BuildRunNow", "Launch Build", "立即运行"),
                    "Theme.TextOnAccent",
                    "Theme.TextOnAccent",
                    11.5f);
            }
        }

        // Footer
        if (this._bpFooterHintText != null) {
            this._bpFooterHintText.Text = isPlayer
                ? (this._bpSingleFile ? "aero_player.exe [embedded .aeropak]" : "aero_player.exe + game.aeropak")
                : (this._bpCompileExe ? "C++17 /GR- + CMake Release" : "C++17 /GR- Source + .aeropak");
        }
        if (this._bpBtnCancel != null) {
            this._bpBtnCancel.SetContent(this.BpLoc("BtnClose", "Close", "关闭"));
        }
        if (this._bpBtnBuildNow != null) {
            this.SetIconChipContent(
                this._bpBtnBuildNow,
                "package_export",
                this.BpLoc("BtnBuildNow", "Build Now", "立即构建"),
                "Theme.TextOnAccent",
                "Theme.TextOnAccent",
                12.5f);
        }
    }
}
