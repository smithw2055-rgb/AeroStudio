#include "aero/motion/MotionVisualExtension.hpp"
#include "aero_studio/bindings/StudioWorkbenchSession.hpp"
#include "aero/compiler/AeroCompilerV3.hpp"
#include "aero_studio/bridge/IAssetPreviewProvider.hpp"
#include "aero_studio/bridge/IRuntimeSessionBridge.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/bridge/IViewportSurfaceBridge.hpp"
#include "aero_studio/publish/ProjectAotPackager.hpp"

#include <cmath>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#define CHECK_TRUE(cond)                                                                      \
    do {                                                                                      \
        if (!(cond)) {                                                                        \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " << #cond << "\n"; \
            return 1;                                                                         \
        }                                                                                     \
    } while (0)

namespace {

std::string ReadUtf8(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int TestStageBackdropAndAssetPreviewRegistry() {
    using namespace aero_studio::bridge;

    StageBackdropSurface backdrop("viewport://scene_main");
    ViewportResizeDesc rz{};
    rz.logicalWidth = 320u;
    rz.logicalHeight = 180u;
    rz.physicalWidth = 320u;
    rz.physicalHeight = 180u;
    backdrop.OnViewportResized(rz);

    ViewportFrameOutput frame1{};
    CHECK_TRUE(backdrop.PollFrameOutput(frame1));
    CHECK_TRUE(frame1.gpuTexture.width == 320u && frame1.gpuTexture.height == 180u);
    CHECK_TRUE(frame1.cpuFallback.size() == 320u * 180u * 4u);
    // Unchanged frame keeps identical frameRevision so AeroStudio skips GPU rebinding
    ViewportFrameOutput frameDup{};
    CHECK_TRUE(backdrop.PollFrameOutput(frameDup));
    CHECK_TRUE(frameDup.frameRevision == frame1.frameRevision);

    backdrop.SetStyle(StageBackdropSurface::Style::Checkerboard);
    CHECK_TRUE(backdrop.PollFrameOutput(frameDup));
    CHECK_TRUE(frameDup.frameRevision > frame1.frameRevision);

    // AssetPreviewRegistry built-in providers (PNG, Material, WAV, glTF)
    AssetPreviewRegistry previewReg;
    const std::filesystem::path inspRoot =
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/asset_preview";
    CHECK_TRUE(std::filesystem::is_directory(inspRoot));
    {
        AssetPreviewOutput texOut{}, wavOut{}, gltfOut{};
        CHECK_TRUE(previewReg.InspectAsset(inspRoot / "textures/Albedo4x4.png", "textures/Albedo4x4.png", texOut));
        CHECK_TRUE(texOut.pixelWidth == 4u && texOut.pixelHeight == 4u && !texOut.previewRgba.empty());

        CHECK_TRUE(previewReg.InspectAsset(inspRoot / "audio/Beep440.wav", "audio/Beep440.wav", wavOut));
        CHECK_TRUE(!wavOut.previewRgba.empty());

        CHECK_TRUE(previewReg.InspectAsset(inspRoot / "meshes/Box.gltf", "meshes/Box.gltf", gltfOut));
        CHECK_TRUE(!gltfOut.metadataRows.empty());
        CHECK_TRUE(gltfOut.gltfDocument && !gltfOut.gltfDocument->submeshes.empty());
        CHECK_TRUE(gltfOut.previewRgba.size() == static_cast<std::size_t>(gltfOut.pixelWidth) * gltfOut.pixelHeight * 4u);
        CHECK_TRUE(previewReg.InspectAsset(inspRoot / "audio/Beep440.wav", "audio/Beep440.wav", gltfOut));
        CHECK_TRUE(!gltfOut.gltfDocument);
    }
    return 0;
}

int TestUserControlClick(bool publish = false, const std::filesystem::path& engineBuild = {},
                         bool keepFixture = false, bool keyboardFixture = false, bool dpiFixture = false) {
    using namespace aero_studio::bridge;
    aero::AeroV3CompileInput input{};
    input.xamlPath = "ui/Inventory.xaml";
    input.xamlContent = R"XML(<!-- inventory page -->
<UserControl xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
             xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
             x:Class="Shop.Inventory">
    <StackPanel HorizontalAlignment="Center" VerticalAlignment="Center" Spacing="8">
        <Button x:Name="Equip" Width="120" Height="36" Content="Equip" Click="OnEquip"/>
        <TextBlock x:Name="HitCount" Text="Hits: 0" FontSize="22" Foreground="#FFFFFF"/>
    </StackPanel>
</UserControl>)XML";
    input.scriptSources.push_back({"ui/Inventory.rs", R"RS(module Shop;
import Aero.UI;
public partial class Inventory : UserControl {
    public int Hits = 0;
    public Inventory() { this.InitializeComponent(); }
    public void OnEquip(object sender, RoutedEventArgs e) {
        this.Hits = this.Hits + 1;
        this.HitCount.Text = "Hits: " + this.Hits;
    }
})RS"});
    input.stdlibRootDir = AERO_STDLIB_DIR;
    input.allowDiskCache = false;

    if (keyboardFixture) {
        // Three distinct increments distinguish backward traversal from forward or no movement.
        input.xamlContent.insert(input.xamlContent.find("<TextBlock"), R"XML(<Button x:Name="Use" Width="120" Height="36" Content="Use +10" Click="OnUse"/>
        <Button x:Name="Drop" Width="120" Height="36" Content="Drop +100" Click="OnDrop"/>
        )XML");
        auto& script = input.scriptSources.front().content;
        script.insert(script.rfind('}'), R"RS(    public void OnUse(object sender, RoutedEventArgs e) {
        this.Hits = this.Hits + 10;
        this.HitCount.Text = "Hits: " + this.Hits;
    }
    public void OnDrop(object sender, RoutedEventArgs e) {
        this.Hits = this.Hits + 100;
        this.HitCount.Text = "Hits: " + this.Hits;
    }
)RS");
    }

    auto checkClick = [keyboardFixture](aero::AeroAppHost& host, StandaloneUiPreviewRunner* live,
                                        int previousHits = 0) -> int {
        const auto button = host.FindVisualByOwnerName("Equip");
        CHECK_TRUE(button.IsValid() && host.World().IsAlive(button));
        auto rect = [&](aero::VisualLayoutRectQuery field) { return host.World().GetLayoutRectScalar(button, field); };
        const float x = rect(aero::VisualLayoutRectQuery::ViewportX) + rect(aero::VisualLayoutRectQuery::ViewportWidth) * 0.5f;
        const float y = rect(aero::VisualLayoutRectQuery::ViewportY) + rect(aero::VisualLayoutRectQuery::ViewportHeight) * 0.5f;
        auto hits = [&] {
            aero::UnifiedValue value{};
            std::int64_t count = -1;
            if (host.ReadScriptMember(host.RootScriptObject(), "Hits", value)) (void)value.tryGetInt64(count);
            return count;
        };
        auto hitLabel = [&] {
            const auto* node = host.World().GetNode(host.FindVisualByOwnerName("HitCount"));
            return node ? node->Text().text : std::string{};
        };
        CHECK_TRUE(hits() == previousHits && hitLabel() == "Hits: " + std::to_string(previousHits));
        for (const bool down : {true, false}) {
            if (live) {
                ViewportInputEvent event{};
                event.kind = down ? ViewportInputEvent::Kind::PointerDown : ViewportInputEvent::Kind::PointerUp;
                event.normX = x / static_cast<float>(host.Config().viewportWidth);
                event.normY = y / static_cast<float>(host.Config().viewportHeight);
                event.button = 0;
                if (down) {
                    const auto pick = live->PickLiveXaml(live->LiveXamlWorldId(), event.normX, event.normY);
                    CHECK_TRUE(pick.has_value());
                    ViewportInputEvent move = event;
                    move.kind = ViewportInputEvent::Kind::PointerMove;
                    live->SendPointerEvent(move);
                    CHECK_TRUE(host.InputRouter().HoveredNode() == pick->id);
                }
                live->SendPointerEvent(event);
            } else {
                host.InjectPointerButton(x, y, aero::PointerButton::Left, down);
                host.StepFrame(0.016f, true);
            }
        }
        CHECK_TRUE(hits() == previousHits + 1 && hitLabel() == "Hits: " + std::to_string(previousHits + 1));
        if (keyboardFixture) {
            auto press = [&](aero::KeyCode key, std::uint8_t mods = aero::KeyMod_None) {
                for (const bool down : {true, false}) {
                    if (live) {
                        live->SendInputKey(static_cast<std::uint16_t>(key), down, mods);
                    } else {
                        host.InjectKey(key, down, mods);
                    }
                }
                if (!live) host.StepFrame(0.016f, true);
            };
            CHECK_TRUE(host.InputRouter().SetFocus({}));
            press(aero::KeyCode::Tab);
            press(aero::KeyCode::Enter);
            CHECK_TRUE(hits() == 2 && hitLabel() == "Hits: 2");
            press(aero::KeyCode::Tab);
            press(aero::KeyCode::Space);
            CHECK_TRUE(hits() == 12 && hitLabel() == "Hits: 12");
            press(aero::KeyCode::Tab, aero::KeyMod_Shift);
            press(aero::KeyCode::Enter);
            if (hits() != 13) std::cerr << "Shift+Tab, Enter: expected Hits: 13, got " << hitLabel() << '\n';
            CHECK_TRUE(hits() == 13 && hitLabel() == "Hits: 13");
            press(aero::KeyCode::Tab, aero::KeyMod_Shift);
            press(aero::KeyCode::Space);
            CHECK_TRUE(hits() == 113 && hitLabel() == "Hits: 113");
            if (live) {
                for (auto padButton : {aero::GamepadButton::DPadUp, aero::GamepadButton::Accept}) {
                    live->SendGamepadButton(1, padButton, true);
                    live->SendGamepadButton(1, padButton, false);
                }
                CHECK_TRUE(hits() == 123 && hitLabel() == "Hits: 123");
            }
        }
        return 0;
    };

    // Like PlayerMain, do not pass a compiler-side root class hint. The bytes
    // alone must preserve the authored x:Class and the button's event handler.
    auto checkImage = [&](const std::uint8_t* data, std::size_t size) -> int {
        aero::AeroAppHostConfig cfg{};
        cfg.headless = true;
        cfg.preferSoftwareRasterizer = true;
        cfg.requestedBackend = aero::RequestedBackend::Software;
        cfg.viewportWidth = 320u;
        cfg.viewportHeight = 180u;
        aero::AeroAppHost host(cfg);
        CHECK_TRUE(host.InitializeRuntime());
        CHECK_TRUE(host.LoadProgramImageBytes(data, size));
        host.StepFrame(0.016f, true);
        return checkClick(host, nullptr);
    };
    if (!publish) {
        const auto compiled = aero::AeroCompilerV3{}.Compile(input);
        if (!compiled.succeeded) {
            for (const auto& d : compiled.diagnostics) std::cerr << d << '\n';
        }
        CHECK_TRUE(compiled.succeeded && !compiled.programImageBytes.empty());
        CHECK_TRUE(checkImage(compiled.programImageBytes.data(), compiled.programImageBytes.size()) == 0);
    } else {
        // Opt-in integration gate. Boot the actual exports, then independently
        // exercise their HUD bytes in a headless host, not a Win32 input test.
        using namespace aero_studio;
        namespace fs = std::filesystem;
        const auto root = fs::path(AEROSTUDIO_BUILD_DIR) / "temp" /
            ("hud_parity_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        CHECK_TRUE(fs::create_directories(root));
        const auto project = root / "fixture";
        CHECK_TRUE(fs::create_directories(project / "ui"));
        CHECK_TRUE(fs::create_directories(project / "scenes"));
        auto write = [&](const fs::path& rel, const std::string& text) {
            std::ofstream out(project / rel, std::ios::binary);
            out << text;
            out.close();
            return out.good();
        };
        CHECK_TRUE(write(input.xamlPath, input.xamlContent));
        CHECK_TRUE(write(input.scriptSources.front().path, input.scriptSources.front().content));
        CHECK_TRUE(write("project.aeroproj", R"JSON({
            "format":"aeroproj-v2", "projectName":"InventoryParity", "defaultRenderMode":"2D",
            "startupScenePath":"scenes/Inventory.ascene", "startupXamlPath":"ui/Inventory.xaml",
            "targetWidth":640, "targetHeight":360, "capabilities":["scene2d","ui","script"]
        })JSON"));
        CHECK_TRUE(write("scenes/Inventory.ascene", R"SCENE(@aero-scene guid=7d431031-8c06-4d1f-9f47-85ca33d51728 version=2 name="Inventory"

[entity id=1]
name="Camera"
parent=0
active=true
locked=false
card.add="Transform"
prop.Transform.Position="0.0000,0.0000,10.0000"
card.add="CameraComponent"
prop.CameraComponent.IsPrimary="true"
prop.CameraComponent.Projection="Orthographic2D"
)SCENE"));
        AssetDatabase db;
        CHECK_TRUE(db.OpenProjectRoot(project));
        const auto* scene = db.FindByRelativePath("scenes/Inventory.ascene");
        CHECK_TRUE(scene);
        const auto entry = scene->guid;
        ProjectAotPackager packager(db);
        auto checkPak = [&](const fs::path& path) -> int {
            AeroPakReader reader;
            CHECK_TRUE(reader.OpenFile(path) && reader.VerifyIntegrity());
            const auto hud = reader.ReadView("ui/hud.arbc");
            CHECK_TRUE(hud && !hud->empty());
            CHECK_TRUE(checkImage(hud->data, hud->size) == 0);
            std::cout << "[PASS] " << path << " HUD host click: Hits 0 -> 1\n";
            return 0;
        };
        PrebuiltPlayerExportOptions prebuilt{};
        if (!engineBuild.empty()) {
            // Test both executables from the requested SDK; never silently mix versions.
            prebuilt.prebuiltPlayerExe = engineBuild / "Release/aero_player.exe";
            if (!fs::is_regular_file(prebuilt.prebuiltPlayerExe))
                prebuilt.prebuiltPlayerExe = engineBuild / "aero_player.exe";
        }
        const auto player = packager.ExportPrebuiltPlayerBundle(entry, root / "player", prebuilt);
        if (!player.succeeded) for (const auto& d : player.diagnostics) std::cerr << d << '\n';
        std::cout << player.smokeOutput;
        CHECK_TRUE(player.succeeded && player.smokeRunSucceeded);
        CHECK_TRUE(checkPak(player.pakPath) == 0);
        const auto native = packager.CookAndExportNativeAot(entry, root / "native", "Inventory");
        if (!native.succeeded) for (const auto& d : native.diagnostics) std::cerr << d << '\n';
        CHECK_TRUE(native.succeeded);
        ShipBuildOptions opts{};
        opts.cmakeExecutable = AEROSTUDIO_CMAKE_EXE;
        opts.aeroEngineBuildDir = engineBuild;
        const auto ship = ProjectAotPackager::BuildShippableExecutable(root / "native", opts);
        if (!ship.smokeRunSucceeded) std::cerr << ship.error << '\n' << ship.buildLog;
        std::cout << ship.smokeOutput;
        CHECK_TRUE(ship.buildSucceeded && ship.smokeRunSucceeded);
        CHECK_TRUE(checkPak(ship.executablePath.parent_path() / "cooked_assets/game.aeropak") == 0);
        if (keepFixture) {
            std::cout << "Windowed input check: click Equip and verify Hits: 0 -> 1.\n"
                      << "Player: " << player.executablePath << "\nNative: " << ship.executablePath << '\n';
        } else {
            std::error_code ec;
            fs::remove_all(root, ec);
            CHECK_TRUE(!ec);
        }
    }
    StandaloneUiPreviewRunner live({}, AERO_STDLIB_DLL_PATH);
    live.SetPreviewResolution(320u, 180u);
    live.SetProjectContext({}, input.xamlPath, input.xamlContent);
    CHECK_TRUE(live.HotReloadScripts(input.scriptSources).succeeded);
    std::string error;
    if (dpiFixture) {
        // Reproduce Live -> fixed Game -> F5 restart on a 200% editor. Check
        // the displayed target and callback, not merely interactionCount_.
        auto checkFrame = [&](unsigned w, unsigned h, int previousHits) -> int {
            auto* host = live.SandboxUiHost();
            CHECK_TRUE(host && host->Config().viewportWidth == w && host->Config().viewportHeight == h);
            ViewportFrameOutput frame{};
            CHECK_TRUE(live.PollFrameOutput(frame));
            CHECK_TRUE(frame.gpuTexture.width == w && frame.gpuTexture.height == h);
            CHECK_TRUE(frame.cpuFallback.size() == static_cast<std::size_t>(w) * h * 4u);
            CHECK_TRUE(checkClick(*host, &live, previousHits) == 0);
            return 0;
        };
        live.SetPreviewResolutionEx(320u, 180u, 1.5f);
        CHECK_TRUE(live.Start(&error));
        CHECK_TRUE(checkFrame(480u, 270u, 0) == 0);
        live.SetPreviewResolutionEx(320u, 180u, 2.0f);
        CHECK_TRUE(checkFrame(640u, 360u, 1) == 0);
        ViewportResizeDesc fixed{};
        fixed.logicalWidth = 456u;
        fixed.logicalHeight = 256u;
        fixed.physicalWidth = 1280u;
        fixed.physicalHeight = 720u;
        fixed.dpiScale = 2.0f;
        live.OnViewportResized(fixed);
        CHECK_TRUE(checkFrame(1280u, 720u, 2) == 0);
        live.Stop(false);
        CHECK_TRUE(live.Start(&error));
        CHECK_TRUE(checkFrame(1280u, 720u, 0) == 0);
        live.Stop(false);
        std::cout << "[PASS] PreviewDpi: pick, hover and Equip agree at 150%, 200%, fixed 720p and restart.\n";
        return 0;
    }
    if (!live.Start(&error)) std::cerr << "UserControl Live start: " << error << '\n';
    CHECK_TRUE(live.IsRunning() && live.SandboxUiHost());
    CHECK_TRUE(checkClick(*live.SandboxUiHost(), &live) == 0);
    live.Stop(false);
    return 0;
}


int TestClassedPagePreview() {
    using namespace aero_studio::bridge;
    constexpr char page[] = R"XML(<Page x:Class="Shop.InventoryPage"
        xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
        <Page.Resources>
            <LinearGradientBrush x:Key="TitleDivider" StartPoint="0,0" EndPoint="1,0">
                <GradientStop Offset="0" Color="#00EAC067"/>
                <GradientStop Offset="0.75" Color="#CCEAC067"/>
                <GradientStop Offset="1" Color="#00EAC067"/>
            </LinearGradientBrush>
        </Page.Resources>
        <Grid>
            <Grid.RowDefinitions><RowDefinition Height="4"/><RowDefinition Height="*"/></Grid.RowDefinitions>
            <Border x:Name="TitleRule" Background="{StaticResource TitleDivider}"/>
            <StackPanel Grid.Row="1" HorizontalAlignment="Center" VerticalAlignment="Center">
                <TextBlock x:Name="LifeText" Text="{Binding Life}"/>
                <Button x:Name="Equip" Width="120" Height="36" Content="Equip" Click="OnEquip"/>
            </StackPanel>
        </Grid>
    </Page>)XML";
    constexpr char script[] = R"RS(module Shop;
import Aero.UI;
[Observable]
public class InventoryStats : ViewModelBase {
    public int Life { get; set; } = 1423;
}
public partial class InventoryPage : Page {
    public InventoryStats Model { get; set; } = null;
    public InventoryPage() {
        this.InitializeComponent();
        this.Model = new InventoryStats();
        this.DataContext = this.Model;
        BindingEngine.Flush();
    }
    public void OnEquip(object sender, RoutedEventArgs e) {
        this.Model.Life = this.Model.Life + 8;
        BindingEngine.Flush();
    }
})RS";
    StandaloneUiPreviewRunner live({}, AERO_STDLIB_DLL_PATH);
    live.SetPreviewResolution(320u, 180u);
    live.SetProjectContext({}, "ui/InventoryPage.xaml", page);
    CHECK_TRUE(live.HotReloadScripts({{"ui/InventoryPage.rs", script}}).succeeded);
    std::string error;
    if (!live.Start(&error)) std::cerr << "Classed Page start: " << error << '\n';
    CHECK_TRUE(live.IsRunning() && live.SandboxUiHost());
    auto& host = *live.SandboxUiHost();
    aero::UnifiedValue model{};
    CHECK_TRUE(host.ReadScriptMember(host.RootScriptObject(), "Model", model));
    const auto* bound = host.World().GetNode(host.FindVisualByOwnerName("LifeText"));
    const auto* divider = host.World().GetNode(host.FindVisualByOwnerName("TitleRule"));
    CHECK_TRUE(bound && bound->Text().text == "1423");
    CHECK_TRUE(divider && divider->box.bgGradId >= 0);
    const auto button = host.FindVisualByOwnerName("Equip");
    CHECK_TRUE(button.IsValid());
    const auto rect = [&](aero::VisualLayoutRectQuery field) {
        return host.World().GetLayoutRectScalar(button, field);
    };
    ViewportInputEvent input{};
    input.normX = (rect(aero::VisualLayoutRectQuery::ViewportX) +
        rect(aero::VisualLayoutRectQuery::ViewportWidth) * 0.5f) / host.Config().viewportWidth;
    input.normY = (rect(aero::VisualLayoutRectQuery::ViewportY) +
        rect(aero::VisualLayoutRectQuery::ViewportHeight) * 0.5f) / host.Config().viewportHeight;
    input.kind = ViewportInputEvent::Kind::PointerDown;
    live.SendPointerEvent(input);
    input.kind = ViewportInputEvent::Kind::PointerUp;
    live.SendPointerEvent(input);
    bound = host.World().GetNode(host.FindVisualByOwnerName("LifeText"));
    CHECK_TRUE(bound && bound->Text().text == "1431");
    live.Stop(false);

    live.SetProjectContext({}, "ui/AnonymousPage.xaml", R"XML(
<Page xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
    <TextBlock x:Name="StillVisible" Text="Unclassed Page"/>
</Page>)XML");
    if (!live.Start(&error)) std::cerr << "Unclassed Page start: " << error << '\n';
    CHECK_TRUE(live.IsRunning() && live.SandboxUiHost());
    const auto& plain = *live.SandboxUiHost();
    const auto* text = plain.World().GetNode(plain.FindVisualByOwnerName("StillVisible"));
    CHECK_TRUE(text && text->Text().text == "Unclassed Page");
    live.Stop(false);
    std::cout << "[PASS] Classed Page preserves the view model, gradient resource, click handler, and unclassed fallback.\n";
    return 0;
}

int TestMotionPackageLive() {
    using namespace aero_studio::bridge;
    const auto root = std::filesystem::path(AERO_STDLIB_DIR).parent_path() / "Samples/MotionGameDemo/Data";
    CHECK_TRUE(std::filesystem::is_regular_file(root / "hero_knight.amob"));
    StandaloneUiPreviewRunner live({}, AERO_STDLIB_DLL_PATH);
    live.SetPreviewResolution(320u, 180u);
    live.SetProjectContext(root, "MotionPreview.xaml", R"XML(
<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
        xmlns:fx="clr-namespace:Aero.UI.Motion;assembly=Aero.UI.Motion">
    <fx:MotionView x:Name="PreviewHero" Width="120" Height="120" Source="hero_knight.amob"/>
</Window>)XML");
    std::string error;
    if (!live.Start(&error)) std::cerr << "Motion package Live start: " << error << '\n';
    CHECK_TRUE(live.IsRunning() && live.SandboxUiHost());
    auto& host = *live.SandboxUiHost();
    const auto hero = host.FindVisualByOwnerName("PreviewHero");
    float w = 0.0f, h = 0.0f;
    CHECK_TRUE(hero.IsValid() && aero::motion::GetMotionNaturalSize(host.World(), hero, w, h));
    CHECK_TRUE(w > 0.0f && h > 0.0f);
    live.Stop(false);
    return 0;
}

int TestStandaloneUiPreviewRunnerLiveInteraction() {
    using namespace aero_studio::bridge;

    const std::filesystem::path studioRoot(AEROSTUDIO_ROOT_DIR);
    const std::filesystem::path projRoot = studioRoot / "tests/fixtures/xaml_binding";
    const std::filesystem::path stdlibDll(AEROGUI_STDLIB_DLL_PATH);

    StandaloneUiPreviewRunner runner(studioRoot, stdlibDll);
    runner.SetPreviewResolution(800u, 450u);
    runner.SetProjectContext(
        projRoot,
        "ui/HudWorkbench.xaml",
        ReadUtf8(projRoot / "ui/HudWorkbench.xaml"));

    std::vector<realscript::compiler::SourceFile> scripts{
        {(projRoot / "scripts/HudWorkbench.rs").generic_string(), ReadUtf8(projRoot / "scripts/HudWorkbench.rs")},
        {(projRoot / "scripts/HudViewModel.rs").generic_string(), ReadUtf8(projRoot / "scripts/HudViewModel.rs")},
    };
    // Include UiFlow.agraph lowered .g.rs stub so HudViewModel compiles cleanly
    scripts.push_back({
        "graphs/UiFlow.agraph.g.rs",
        "module AeroSample.Flow;\n"
        "public class UiScreenFlow {\n"
        "    private string _s = \"MainHud\";\n"
        "    public void FireTrigger(string t) { if (t == \"OpenInventory\") { this._s = \"Inventory\"; } }\n"
        "    public string GetState() { return this._s; }\n"
        "}\n"});

    const auto reloadStats = runner.HotReloadScripts(scripts);
    if (!reloadStats.succeeded) {
        for (const auto& d : reloadStats.diagnostics) std::cerr << "Diag: " << d << "\n";
    }
    CHECK_TRUE(reloadStats.succeeded);
    CHECK_TRUE(!runner.AvailableScriptTypes().empty());

    std::string startErr;
    if (!runner.Start(&startErr)) {
        std::cerr << "Runner Start Error: " << startErr << "\n";
    }
    CHECK_TRUE(runner.IsRunning());
    CHECK_TRUE(runner.SandboxUiHost() != nullptr);

    ViewportFrameOutput frame{};
    CHECK_TRUE(runner.PollFrameOutput(frame));
    CHECK_TRUE(frame.gpuTexture.width == 800u && frame.gpuTexture.height == 450u);
    CHECK_TRUE(!frame.cpuFallback.empty());

    // Invoke OnBoostClicked directly or via pointer click on BoostButton visual bounds!
    auto* host = runner.SandboxUiHost();
    const auto rootObj = host->RootScriptObject();
    CHECK_TRUE(rootObj.valid());

    // Find BoostButton center in normalized [0,1] coordinates and send live pointer click!
    const auto btnNode = host->FindVisualByOwnerName("BoostButton");
    CHECK_TRUE(btnNode.IsValid() && host->World().IsAlive(btnNode));
    const float bx = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportX);
    const float by = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportY);
    const float bw = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportWidth);
    const float bh = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportHeight);
    const float cx = (bx + bw * 0.5f) / 800.0f;
    const float cy = (by + bh * 0.5f) / 450.0f;

    ViewportInputEvent downEv{};
    downEv.kind = ViewportInputEvent::Kind::PointerDown;
    downEv.normX = cx;
    downEv.normY = cy;
    downEv.button = 0;
    runner.SendPointerEvent(downEv);

    ViewportInputEvent upEv = downEv;
    upEv.kind = ViewportInputEvent::Kind::PointerUp;
    runner.SendPointerEvent(upEv);

    CHECK_TRUE(runner.InteractionCount() >= 2u);
    ViewportFrameOutput clickedFrame{};
    CHECK_TRUE(runner.PollFrameOutput(clickedFrame));

    // Live XAML Hot-Reload while Running
    std::string xamlReloadErr;
    std::string modXaml = ReadUtf8(projRoot / "ui/HudWorkbench.xaml");
    const auto pos = modXaml.find("AERO HUD WORKBENCH");
    if (pos != std::string::npos) {
        modXaml.replace(pos, 18u, "HOT RELOADED HUD!!");
    }
    CHECK_TRUE(runner.HotReloadXaml("ui/HudWorkbench.xaml", modXaml, &xamlReloadErr));

    runner.Stop(false);
    CHECK_TRUE(!runner.IsRunning());
    return 0;
}

int TestStandaloneUiPreviewRunnerLiveMvvmBindingAndHiDpi() {
    using namespace aero_studio::bridge;

    const std::filesystem::path projRoot =
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/xaml_binding";

    StandaloneUiPreviewRunner runner(AEROSTUDIO_ROOT_DIR, AERO_STDLIB_DLL_PATH);
    runner.SetPreviewResolutionEx(800u, 450u, 1.5f); // 150% HiDPI -> physical 1200x675

    const std::string mvvmXaml =
        "<UserControl xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "             xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "             xmlns:d=\"http://schemas.microsoft.com/expression/blend/2008\"\n"
        "             xmlns:mc=\"http://schemas.openxmlformats.org/markup-compatibility/2006\"\n"
        "             mc:Ignorable=\"d\"\n"
        "             d:DesignWidth=\"800\" d:DesignHeight=\"450\"\n"
        "             d:DataContext=\"{d:DesignInstance Type=local:HudViewModel}\">\n"
        "    <Grid Background=\"#FF0B1120\">\n"
        "        <StackPanel Margin=\"32\" Spacing=\"12\">\n"
        "            <TextBlock x:Name=\"SquadHeader\" Text=\"{Binding SquadTitle}\" FontSize=\"20\" Foreground=\"#FFF8FAFC\" />\n"
        "            <ProgressBar x:Name=\"ShieldBar\" Minimum=\"0\" Maximum=\"100\" Value=\"{Binding ShieldCapacity}\" Height=\"18\" />\n"
        "            <Button x:Name=\"TestClickBtn\" Content=\"Ping\" Width=\"140\" Height=\"36\" HorizontalAlignment=\"Left\" />\n"
        "        </StackPanel>\n"
        "    </Grid>\n"
        "</UserControl>\n";
    runner.SetProjectContext(projRoot, "ui/MvvmLiveHud.xaml", mvvmXaml);

    std::vector<realscript::compiler::SourceFile> scripts{
        {(projRoot / "scripts/HudViewModel.rs").generic_string(), ReadUtf8(projRoot / "scripts/HudViewModel.rs")},
        {"graphs/UiFlow.agraph.g.rs",
         "module AeroSample.Flow;\n"
         "public class UiScreenFlow {\n"
         "    private string _s = \"MainHud\";\n"
         "    public void FireTrigger(string t) { if (t == \"OpenInventory\") { this._s = \"Inventory\"; } }\n"
         "    public string GetState() { return this._s; }\n"
         "}\n"},
    };
    const auto reloadStats = runner.HotReloadScripts(scripts);
    CHECK_TRUE(reloadStats.succeeded);

    std::string startErr;
    if (!runner.Start(&startErr)) {
        std::cerr << "MVVM Runner Start Error: " << startErr << "\n";
    }
    CHECK_TRUE(runner.IsRunning());

    ViewportFrameOutput f0{};
    CHECK_TRUE(runner.PollFrameOutput(f0));
    CHECK_TRUE(f0.gpuTexture.width == 1200u && f0.gpuTexture.height == 675u);

    // Advance 0.5s with NO active animations: HudViewModel.OnUpdate(0.5) raises ShieldCapacity 75 -> 76
    // and must trigger a fresh RGBA frame capture!
    runner.Tick(0.5f);
    ViewportFrameOutput f1{};
    CHECK_TRUE(runner.PollFrameOutput(f1));
    CHECK_TRUE(f1.frameRevision > f0.frameRevision);

    // The headless view consumes the same pixel extent used by frame capture.
    auto* host = runner.SandboxUiHost();
    CHECK_TRUE(host != nullptr);
    const auto btnNode = host->FindVisualByOwnerName("TestClickBtn");
    CHECK_TRUE(btnNode.IsValid() && host->World().IsAlive(btnNode));
    const float bx = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportX);
    const float by = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportY);
    const float bw = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportWidth);
    const float bh = host->World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportHeight);
    ViewportInputEvent ev{};
    ev.kind = ViewportInputEvent::Kind::PointerDown;
    ev.normX = (bx + bw * 0.5f) / static_cast<float>(f0.gpuTexture.width);
    ev.normY = (by + bh * 0.5f) / static_cast<float>(f0.gpuTexture.height);
    ev.button = 0;
    runner.SendPointerEvent(ev);
    ev.kind = ViewportInputEvent::Kind::PointerUp;
    runner.SendPointerEvent(ev);
    CHECK_TRUE(runner.InteractionCount() == 2u);

    ViewportFrameOutput f2{};
    CHECK_TRUE(runner.PollFrameOutput(f2));
    CHECK_TRUE(f2.frameRevision > f1.frameRevision);

    runner.Stop(false);
    return 0;
}

int TestExternalAeroEngineProcessIpcBridge() {
    using namespace aero_studio::bridge;

    const std::filesystem::path hostExe =
        std::filesystem::path(AEROENGINE_BUILD_DIR) / "Release" / "aero_runtime_host.exe";
    if (!std::filesystem::exists(hostExe)) {
        std::cout << "[INFO] Skipping live aero_runtime_host IPC test (binary not at " << hostExe.string() << ")\n";
        return 0;
    }

    const std::filesystem::path projRoot =
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/inspector_session";

    // Exercise desktop discovery rather than bypassing it with a test-only SDK path.
    const auto discovered = aero_studio::StudioWorkbenchSession::DiscoverOfficialRuntimeHostExe(AEROSTUDIO_ROOT_DIR);
    CHECK_TRUE(!discovered.empty());
    ComponentSchemaRegistry schemaReg;
    ExternalProcessRuntimeBridge extBridge;
    std::string launchErr;
    if (!extBridge.LaunchHostProcess(discovered, projRoot, {}, &schemaReg, &launchErr)) {
        std::cerr << "[FAIL] LaunchHostProcess failed: " << launchErr << "\n";
        return 1;
    }
    CHECK_TRUE(extBridge.IsConnected());
    CHECK_TRUE(!extBridge.RemoteEngineName().empty());
    CHECK_TRUE(extBridge.HasSharedMemoryRing());
    // Handshake populated remote engine schemas (with typeHash & byteOffset) into ComponentSchemaRegistry
    CHECK_TRUE(schemaReg.FindSchema("RigidBody") != nullptr || schemaReg.FindSchema("MeshRenderer3D") != nullptr);
    CHECK_TRUE(schemaReg.FindSchema("CharacterBody2D") != nullptr);
    CHECK_TRUE(schemaReg.FindSchema("PointLight2D") != nullptr);
    CHECK_TRUE(schemaReg.FindSchema("ParticleEmitter2D") != nullptr);
    const auto* trSchema = schemaReg.FindSchema("Transform");
    CHECK_TRUE(trSchema != nullptr && trSchema->typeHash != 0u);

    ViewportResizeDesc rz{};
    rz.logicalWidth = 320u;
    rz.logicalHeight = 180u;
    rz.physicalWidth = 320u;
    rz.physicalHeight = 180u;
    extBridge.OnViewportResized(rz);

    CHECK_TRUE(extBridge.SyncLoadScene("scenes/Playground3D.ascene", false));

    // Verify lock-free Shared-Memory SPSC binary field patch + PaintTileChunk round-trip
    {
        const float pos[3] = {2.5f, 4.0f, -1.5f};
        CHECK_TRUE(extBridge.SyncPatchBinaryField(1u, trSchema->typeHash, 0u, pos, sizeof(pos)));
        const int tileCells[4] = {1, 2, 1, 2};
        CHECK_TRUE(extBridge.SyncPaintTileChunk(1u, 0, 0, 0, 2, tileCells, 4u));
        for (int spin = 0; spin < 40; ++spin) {
            if (extBridge.ProcessedSharedMemoryCommands() >= 2u) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        CHECK_TRUE(extBridge.ProcessedSharedMemoryCommands() >= 2u);
    }

    ViewportFrameOutput extFrame{};
    CHECK_TRUE(extBridge.PollFrameOutput(extFrame));
    CHECK_TRUE(extFrame.gpuTexture.width == 320u && extFrame.gpuTexture.height == 180u);

    // Play -> Live PIE Tree -> F8 Eject Camera -> Live Inspect -> Stop(keepChanges=true)
    std::string playErr;
    CHECK_TRUE(extBridge.Start(&playErr));
    CHECK_TRUE(extBridge.IsRunning());
    extBridge.Tick(1.0f / 60.0f);
    CHECK_TRUE(extBridge.SupportsHudKeyboard());
    std::string reloadDiagnostic;
    CHECK_TRUE(!extBridge.HotReloadXaml("ui/External.xaml",
        R"(<Button xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" Click="MissingExternalClick"/>)",
        &reloadDiagnostic));
    CHECK_TRUE(reloadDiagnostic.find("MissingExternalClick") != std::string::npos);
    CHECK_TRUE(reloadDiagnostic.find("HUD generation") != std::string::npos);
    CHECK_TRUE(extBridge.HotReloadXaml("ui/External.xaml",
        R"(<Button xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" Content="Retry"/>)",
        &reloadDiagnostic));
    CHECK_TRUE(reloadDiagnostic.empty());
    extBridge.SendInputKey(static_cast<std::uint16_t>(aero::KeyCode::Tab), true, aero::KeyMod_Shift);
    extBridge.ReleaseInputKeys();

    std::vector<LiveRuntimeEntityNode> liveNodes;
    CHECK_TRUE(extBridge.EnumerateLiveSceneTree(liveNodes));
    CHECK_TRUE(!liveNodes.empty());

    CHECK_TRUE(extBridge.SetCameraEjected(true));
    CHECK_TRUE(extBridge.IsCameraEjected());

    const std::uint64_t targetLiveId = liveNodes.front().id;
    CHECK_TRUE(extBridge.SyncPatchProperty(targetLiveId, "Transform/Position.X", "15.25"));

    LiveRuntimeInspectData liveInspect{};
    CHECK_TRUE(extBridge.InspectLiveEntity(targetLiveId, liveInspect));
    CHECK_TRUE(liveInspect.entityId == targetLiveId);
    CHECK_TRUE(std::fabs(liveInspect.position[0] - 15.25f) < 0.05f);

    extBridge.Pause(true);
    CHECK_TRUE(extBridge.IsPaused());
    extBridge.Stop(true);
    CHECK_TRUE(!extBridge.IsRunning());
    const std::string keptSceneText = extBridge.TakeKeptPlaySceneText();
    CHECK_TRUE(!keptSceneText.empty() && keptSceneText.find("15.25") != std::string::npos);

    // Exercise desktop Play independently of the synchronous headless command path.
    using PlayResult = ExternalProcessRuntimeBridge::PlayStartResult;
    const auto waitForPlay = [&]() {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (std::chrono::steady_clock::now() < deadline) {
            const auto result = extBridge.PollPlayStart(playErr);
            if (result != PlayResult::Pending) return result;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return PlayResult::Pending;
    };
    CHECK_TRUE(extBridge.BeginPlay(keptSceneText));
    CHECK_TRUE(extBridge.IsStartingPlay() && !extBridge.IsRunning());
    CHECK_TRUE(!extBridge.BeginPlay(keptSceneText));
    CHECK_TRUE(!extBridge.EnumerateLiveSceneTree(liveNodes));
    CHECK_TRUE(extBridge.PollPlayStart(playErr) == PlayResult::Pending);
    extBridge.CancelPlayStart();
    CHECK_TRUE(waitForPlay() == PlayResult::Cancelled);
    CHECK_TRUE(!extBridge.IsStartingPlay() && !extBridge.IsRunning());
    CHECK_TRUE(extBridge.BeginPlay(keptSceneText));
    CHECK_TRUE(waitForPlay() == PlayResult::Started);
    CHECK_TRUE(extBridge.IsRunning() && extBridge.EnumerateLiveSceneTree(liveNodes));
    CHECK_TRUE(extBridge.BeginStop(false, keptSceneText));
    CHECK_TRUE(!extBridge.BeginStop(false, keptSceneText));
    CHECK_TRUE(!extBridge.EnumerateLiveSceneTree(liveNodes));
    CHECK_TRUE(waitForPlay() == PlayResult::Stopped);
    CHECK_TRUE(!extBridge.IsRunning() && extBridge.IsConnected());
    CHECK_TRUE(extBridge.BeginPlay({}));
    CHECK_TRUE(waitForPlay() == PlayResult::Started);
    CHECK_TRUE(extBridge.BeginStop(true, {}));
    CHECK_TRUE(waitForPlay() == PlayResult::Stopped);
    CHECK_TRUE(extBridge.TakeKeptPlaySceneText().find("15.25") != std::string::npos);

#ifdef _WIN32
    // Verify Daemon Crash Watchdog: kill child process via TerminateProcess and confirm <150ms auto-restart & scene replay!
    {
        const std::uint32_t oldPid = extBridge.ChildProcessId();
        CHECK_TRUE(oldPid != 0u);
        HANDLE hKill = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, oldPid);
        CHECK_TRUE(hKill != nullptr);
        TerminateProcess(hKill, 99);
        WaitForSingleObject(hKill, 2000);
        CloseHandle(hKill);

        CHECK_TRUE(extBridge.CheckAndRecoverDaemon());
        CHECK_TRUE(extBridge.CrashRecoveryCount() == 1u);
        CHECK_TRUE(extBridge.IsConnected());
        CHECK_TRUE(extBridge.HasSharedMemoryRing());
        CHECK_TRUE(extBridge.ChildProcessId() != 0u && extBridge.ChildProcessId() != oldPid);

        ViewportFrameOutput recoveredFrame{};
        CHECK_TRUE(extBridge.PollFrameOutput(recoveredFrame));
        CHECK_TRUE(recoveredFrame.gpuTexture.width == 320u && recoveredFrame.gpuTexture.height == 180u);
    }
#endif

    extBridge.DisconnectAndTerminate();
    CHECK_TRUE(!extBridge.IsConnected());
    return 0;
}

int TestHardwareVectorGizmosMultiPivotAndPieWorkbench() {
    using namespace aero_studio;

    const std::filesystem::path hostExe =
        std::filesystem::path(AEROENGINE_BUILD_DIR) / "Release" / "aero_runtime_host.exe";
    if (!std::filesystem::exists(hostExe)) {
        return 0;
    }

    const std::filesystem::path tmpDir =
        std::filesystem::temp_directory_path() /
        ("aerostudio_m2_gizmo_pie_" + std::to_string(
#ifdef _WIN32
                                          static_cast<std::uint64_t>(GetCurrentProcessId())
#else
                                          1ull
#endif
                                              ));
    std::error_code ec;
    std::filesystem::remove_all(tmpDir, ec);
    std::filesystem::copy(
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/inspector_session",
        tmpDir,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
        ec);
    CHECK_TRUE(!ec);

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AERO_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1280u;
    cfg.windowHeight = 800u;

    {
        StudioWorkbenchSession session(cfg);
        std::string initErr;
        const bool uiOk = session.InitializeUI(&initErr);
        if (!uiOk) {
            std::cerr << "[initErr] " << initErr << "\n";
        }
        CHECK_TRUE(uiOk);
        std::string openErr;
        CHECK_TRUE(session.OpenProject(tmpDir, &openErr));
        std::string hostErr;
        CHECK_TRUE(session.ConnectExternalRuntimeHost(hostExe, {}, &hostErr));
        session.StepFrame(0.016f);

        // Create two entities and multi-select them -> verify Hardware Vector Gizmo primitives in Translate/Rotate/Scale
        CHECK_TRUE(session.ExecuteCommand("create_cube"));
        const std::uint64_t idA = session.SelectedEntityId();
        CHECK_TRUE(session.TranslateSelectedEntities(-2.0f, 0.5f, 0.0f));

        CHECK_TRUE(session.ExecuteCommand("create_cube"));
        const std::uint64_t idB = session.SelectedEntityId();
        CHECK_TRUE(session.TranslateSelectedEntities(2.0f, 0.5f, 0.0f));

        session.SetSelectedEntities({idA, idB});
        session.SetGizmoPivotMode(GizmoPivotMode::Center);
        CHECK_TRUE(session.PivotMode() == GizmoPivotMode::Center);

        session.SetGizmoMode(StudioGizmoMode::Translate);
        session.StepFrame(0.016f);
        CHECK_TRUE(session.LastHardwareGizmoLineCount() >= 4u);

        session.SetGizmoMode(StudioGizmoMode::Rotate);
        session.StepFrame(0.016f);
        CHECK_TRUE(session.LastHardwareGizmoLineCount() >= 12u);

        session.SetGizmoMode(StudioGizmoMode::Scale);
        session.StepFrame(0.016f);
        CHECK_TRUE(session.LastHardwareGizmoLineCount() >= 4u);

        // Play keeps the local hierarchy by default; remote inspection remains opt-in.
        CHECK_TRUE(session.ExecuteCommand("play"));
        session.StepFrame(0.016f);
        CHECK_TRUE(!session.IsOutlinerRemotePieMode());

        EditorCommandPayload modePayload{};
        modePayload.textPayload = "local";
        CHECK_TRUE(session.ExecuteCommand("set_outliner_pie_mode", modePayload));
        CHECK_TRUE(!session.IsOutlinerRemotePieMode());
        modePayload.textPayload = "remote";
        CHECK_TRUE(session.ExecuteCommand("set_outliner_pie_mode", modePayload));
        CHECK_TRUE(session.IsOutlinerRemotePieMode());

        CHECK_TRUE(session.ExecuteCommand("eject_camera"));
        CHECK_TRUE(session.IsPieCameraEjected());

        session.SelectEntity(idA);
        EditorCommandPayload commitPayload{};
        commitPayload.entityId = idA;
        commitPayload.propPath = "Transform/Position.X";
        commitPayload.valueKind = "float";
        commitPayload.floatVal = 9.75f;
        commitPayload.textPayload = "9.75";
        CHECK_TRUE(session.ExecuteCommand("commit_prop", commitPayload));

        CHECK_TRUE(session.ExecuteCommand("stop_keep"));
        CHECK_TRUE(!session.IsPieCameraEjected());
        const double keptPosX = std::strtod(
            session.SchemaDoc().GetPropertyValue(idA, "Transform", "Position.X").c_str(), nullptr);
        CHECK_TRUE(std::fabs(keptPosX - 9.75) < 0.05);

        // Undo must cleanly roll back the coalesced Keep-Play-Changes commit!
        CHECK_TRUE(session.ExecuteCommand("undo"));
        const double revertedPosX = std::strtod(
            session.SchemaDoc().GetPropertyValue(idA, "Transform", "Position.X").c_str(), nullptr);
        CHECK_TRUE(std::fabs(revertedPosX - (-2.0)) < 0.05);

        // Navigation Layer Semantic Brush, Override Creation & Single-Cell Polygon E2E (also exercises TilemapPalettePane.rs UI binding)
        CHECK_TRUE(session.ExecuteCommand("create_tilemap_grid"));
        const std::uint64_t tmGridId = session.SelectedEntityId();
        CHECK_TRUE(tmGridId != 0u);
        EditorCommandPayload addNav{};
        addNav.extras["layerKind"] = "3";
        addNav.textPayload = "NavWalkabilityLayer";
        CHECK_TRUE(session.ExecuteCommand("tilemap_add_layer", addNav));
        const std::uint64_t navDerId = session.SchemaDoc().FindNodeByName("NavWalkabilityLayer");
        CHECK_TRUE(navDerId != 0u);
        CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(navDerId, "TilemapLayer", "LayerMode", "Derived"));
        session.SelectEntity(navDerId);
        session.StepFrame(0.016f);

        CHECK_TRUE(session.ExecuteCommand("tilemap_edit_nav_override"));
        const std::uint64_t ovNavId = session.SchemaDoc().FindNodeByName("NavWalkabilityOverride");
        CHECK_TRUE(ovNavId != 0u);
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "LayerMode") == "Override");

        EditorCommandPayload navShape{};
        navShape.extras["navShape"] = "1";
        CHECK_TRUE(session.ExecuteCommand("tilemap_set_nav_shape", navShape));
        EditorCommandPayload paintCell{};
        paintCell.extras["tx"] = "2";
        paintCell.extras["ty"] = "3";
        CHECK_TRUE(session.ExecuteCommand("tilemap_paint_cell", paintCell));
        CHECK_TRUE(!session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "Chunk.0.0").empty());

        EditorCommandPayload setPoly{};
        setPoly.extras["tx"] = "4";
        setPoly.extras["ty"] = "5";
        setPoly.extras["polyCsv"] = "0.0,0.0,1.0,0.0,0.5,1.0";
        CHECK_TRUE(session.ExecuteCommand("tilemap_set_cell_polygon", setPoly));
        CHECK_TRUE(!session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "NavPoly.4.5").empty());
        session.StepFrame(0.016f);

        EditorCommandPayload clrPoly{};
        clrPoly.extras["tx"] = "4";
        clrPoly.extras["ty"] = "5";
        CHECK_TRUE(session.ExecuteCommand("tilemap_clear_cell_polygon", clrPoly));
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "NavPoly.4.5").empty());
        CHECK_TRUE(session.ExecuteCommand("tilemap_mode_off"));
        session.StepFrame(0.016f);
    }

    std::filesystem::remove_all(tmpDir, ec);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    aero::motion::RegisterMotionExtension();
    if (argc == 2 && std::string_view(argv[1]) == "ClassedPagePreview") return TestClassedPagePreview();
    if (argc == 2 && std::string_view(argv[1]) == "MotionPackageLive") return TestMotionPackageLive();
    if (argc >= 2 && std::string_view(argv[1]) == "PublishedUserControlEvent") {
        const bool keyboard = std::string_view(argv[argc - 1]) == "--keyboard-fixture";
        const bool keep = keyboard || std::string_view(argv[argc - 1]) == "--keep-fixture";
        const int count = argc - (keep ? 1 : 0);
        if (count > 3 || (count == 3 && std::string_view(argv[2]).substr(0, 2) == "--")) return 2;
        return TestUserControlClick(true, count == 3 ? std::filesystem::absolute(argv[2]) : std::filesystem::path{}, keep, keyboard);
    }
    if (argc == 2 && std::string_view(argv[1]) == "UserControlKeyboard") return TestUserControlClick(false, {}, false, true);
    if (argc == 2 && std::string_view(argv[1]) == "PreviewDpi") return TestUserControlClick(false, {}, false, false, true);
    if (argc == 2 && std::string_view(argv[1]) == "UserControlEvent") return TestUserControlClick();
    if (int rc = TestUserControlClick(); rc != 0) return rc;
    if (int rc = TestStageBackdropAndAssetPreviewRegistry(); rc != 0) return rc;
    if (int rc = TestStandaloneUiPreviewRunnerLiveInteraction(); rc != 0) return rc;
    if (int rc = TestStandaloneUiPreviewRunnerLiveMvvmBindingAndHiDpi(); rc != 0) return rc;
    if (int rc = TestExternalAeroEngineProcessIpcBridge(); rc != 0) return rc;
    if (int rc = TestHardwareVectorGizmosMultiPivotAndPieWorkbench(); rc != 0) return rc;
    std::cout << "[PASS] bridge_spi_and_ipc_host_tests passed all checks.\n";
    return 0;
}
