
#include "../src/editor/bindings/XamlValueCurve.hpp"

int TestXamlValueCurveSampling(const std::filesystem::path& canonicalInventory = {}) {
    using namespace aero_studio::xaml_value_curve;
    constexpr auto approx = [](float actual, float expected) { return std::fabs(actual - expected) < 0.00015f; };
    const std::string source = R"X(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
 <Grid.Resources>
  <Storyboard x:Key="Anim.Sample">
   <DoubleAnimationUsingKeyFrames Storyboard.TargetName="Part" Storyboard.TargetProperty="(UIElement.Opacity)" BeginTime="200ms">
    <LinearDoubleKeyFrame KeyTime="0" Value=".1"/>
    <LinearDoubleKeyFrame KeyTime="1s" Value=".8"/>
    <DiscreteDoubleKeyFrame KeyTime="00:00:02.000" Value=".2"/>
    <SplineDoubleKeyFrame KeyTime="3" Value=".7" KeySpline=".25,0 .75,.5"/>
    <EasingDoubleKeyFrame KeyTime="4" Value=".9">
      <EasingDoubleKeyFrame.EasingFunction><CircleEase EasingMode="EaseInOut"/></EasingDoubleKeyFrame.EasingFunction>
    </EasingDoubleKeyFrame>
    <EasingDoubleKeyFrame KeyTime="5" Value=".65">
      <EasingDoubleKeyFrame.EasingFunction><BackEase EasingMode="EaseIn" Amplitude="1.7"/></EasingDoubleKeyFrame.EasingFunction>
    </EasingDoubleKeyFrame>
   </DoubleAnimationUsingKeyFrames>
  </Storyboard>
  <ControlTemplate x:Key="Other" TargetType="Button">
   <Grid x:Name="Part">
    <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="Group">
      <VisualState x:Name="Hover"><Storyboard>
        <DoubleAnimationUsingKeyFrames Storyboard.TargetName="Part" Storyboard.TargetProperty="Opacity">
         <LinearDoubleKeyFrame KeyTime="0" Value=".6"/>
         <LinearDoubleKeyFrame KeyTime="1" Value=".9"/>
        </DoubleAnimationUsingKeyFrames>
      </Storyboard></VisualState>
    </VisualStateGroup></VisualStateManager.VisualStateGroups>
   </Grid>
  </ControlTemplate>
 </Grid.Resources>
 <Border x:Name="Part"/>
</Grid>)X";
    auto locate = [](const aero::XamlDomDocument& dom, std::string_view name) {
        for (const auto& el : dom.Elements())
            if (Tag(el) == "Storyboard" &&
                (dom.GetAttributeValue(el.id, "x:Key").value_or("") == name ||
                 (!dom.GetAttributeValue(el.id, "x:Key") && dom.GetElement(el.parentId) &&
                  Name(dom, *dom.GetElement(el.parentId)) == name)))
                return el.id;
        return std::int32_t{-1};
    };
    aero::XamlDomDocument dom;
    CHECK_TRUE(aero::XamlDomDocument::Parse(source, dom));
    const auto board = locate(dom, "Anim.Sample");
    const auto nested = locate(dom, "Hover");
    CHECK_TRUE(board >= 0 && nested >= 0);
    const auto track = dom.GetElement(board)->children.front();
    const auto scope = dom.RootElementId();
    const auto channel = Inspect(dom, scope, board, track);
    CHECK_TRUE(channel.keys.size() == 6 && channel.differsInCompiledPlayback && channel.target == "Part");
    CHECK_TRUE(channel.note.find("compiled Preview") != std::string::npos);
    CHECK_TRUE(!Sample(channel, .19f) && !Sample(channel, std::numeric_limits<float>::infinity()));
    CHECK_TRUE(approx(Sample(channel, .7f).value_or(-1), .45f));
    CHECK_TRUE(approx(Sample(channel, 1.8f).value_or(-1), .8f));
    CHECK_TRUE(approx(Sample(channel, 2.2f).value_or(-1), .2f));
    CHECK_TRUE(approx(Sample(channel, 2.7f).value_or(-1), .35625f));
    CHECK_TRUE(approx(Sample(channel, 3.45f).value_or(-1), .7133975f));
    CHECK_TRUE(approx(Sample(channel, 12.f).value_or(-1), .65f));
    CHECK_TRUE(approx(Sample(channel, 1.8f).value_or(-1), .8f)); // backward scrub
    const auto& back = channel.keys.back();
    CHECK_TRUE(back.easeParamMask == 1u && approx(back.easeParam0, 1.7f));
    auto pointSpec = EncodePoints(channel, false);
    auto sampleSpec = EncodePoints(channel, true);
    CHECK_TRUE(std::count(pointSpec.begin(), pointSpec.end(), ',') == 5);
    CHECK_TRUE(sampleSpec.size() > pointSpec.size());
    std::string hold;
    AppendPoint(hold, channel.keys[2].timeSec, channel.keys[1].scalarValue);
    AppendPoint(hold, channel.keys[2].timeSec, channel.keys[2].scalarValue);
    CHECK_TRUE(sampleSpec.find(hold) != std::string::npos);
    CHECK_TRUE(ActiveBoard(dom, scope, board, -1, "Anim.Sample", "", ""));
    CHECK_TRUE(!ActiveBoard(dom, scope, board, -1, "Other", "", ""));
    const auto nestedScope = aero_studio::xaml_ops::NameScopeOf(dom, nested);
    const auto nestedState = dom.GetElement(nested)->parentId;
    CHECK_TRUE(nestedScope != scope && ActiveBoard(dom, nestedScope, nested, nestedState, "", "Group", "Hover"));
    CHECK_TRUE(!ActiveBoard(dom, nestedScope, nested, nestedState, "", "Other", "Hover"));
    CHECK_TRUE(Inspect(dom, scope, nested, dom.GetElement(nested)->children.front()).keys.empty());
    CHECK_TRUE(Inspect(dom, scope, board, dom.GetElement(nested)->children.front()).keys.empty());
    CHECK_TRUE(dom.SourceText() == source);

    // Cross-check actual VisualAnimationEngine application against the
    // authoring sampler, without clamping the sampled data or editing XAML.
    for (const float t : {0.7f, 1.8f, 2.2f, 2.7f, 3.45f, 4.5f}) {
        aero::VisualWorld world(nullptr, nullptr);
        const auto node = world.CreateNode(aero::VisualKind::Box);
        world.SetRoot(node);
        aero::VisualAnimationEngine engine;
        engine.StartKeyFrames(node, aero::VisualAnimProp::Opacity, channel.keys);
        engine.Tick(t, world);
        const auto engineValue = aero::VisualAnimationEngine::ReadCurrentScalarProp(world, node, aero::VisualAnimProp::Opacity);
        const auto value = Sample(channel, t);
        CHECK_TRUE(value && approx(engineValue, std::clamp(*value, 0.f, 1.f)));
    }
    for (const auto& pair : std::array<std::pair<std::string_view, std::string_view>, 7>{{
        {"CircleEase", "UnknownEase"}, {"Value=\".1\"", "Value=\"{Binding Gain}\""},
        {"BeginTime=\"200ms\"", "BeginTime=\"Auto\""},
        {"KeyTime=\"3\"", "KeyTime=\"00:00:02.000\""},
        {"KeyTime=\"1s\"", "KeyTime=\"Paced\""},
        {"KeySpline=\".25,0 .75,.5\"", "KeySpline=\".25,1.2 .75,.5\""},
        {"Storyboard.TargetProperty=\"(UIElement.Opacity)\"", "Storyboard.TargetProperty=\"(Panel.Background).(Brush.Opacity)\""},
    }}) {
        auto bad = source;
        const auto at = bad.find(pair.first);
        CHECK_TRUE(at != std::string::npos);
        bad.replace(at, pair.first.size(), pair.second);
        aero::XamlDomDocument invalid;
        CHECK_TRUE(aero::XamlDomDocument::Parse(bad, invalid));
        const auto b = locate(invalid, "Anim.Sample");
        CHECK_TRUE(b >= 0);
        CHECK_TRUE(Inspect(invalid, invalid.RootElementId(), b, invalid.GetElement(b)->children.front()).keys.empty());
        CHECK_TRUE(invalid.SourceText() == bad);
    }
    if (!canonicalInventory.empty()) {
        std::ifstream file(canonicalInventory, std::ios::binary);
        CHECK_TRUE(file.good());
        const std::string markup((std::istreambuf_iterator<char>(file)), {});
        aero::XamlDomDocument inventory;
        CHECK_TRUE(aero::XamlDomDocument::Parse(markup, inventory));
        const auto b = locate(inventory, "Anim.Intro");
        CHECK_TRUE(b >= 0);
        Channel c;
        for (const auto id : inventory.GetElement(b)->children) {
            const auto* el = inventory.GetElement(id);
            if (el && Attr(inventory, *el, "Storyboard.TargetName") == "Stats") {
                c = Inspect(inventory, inventory.RootElementId(), b, id);
                break;
            }
        }
        CHECK_TRUE(c.keys.size() == 3 && !c.differsInCompiledPlayback);
        for (int i = 0; i < 2; ++i) {
            CHECK_TRUE(approx(Sample(c, 1.675f).value_or(-1), .0669873f));
            CHECK_TRUE(approx(Sample(c, 1.75f).value_or(-1), .5f));
            CHECK_TRUE(approx(Sample(c, 1.825f).value_or(-1), .9330127f));
        }
        CHECK_TRUE(inventory.SourceText() == markup);
        std::cout << "[PASS] Canonical Inventory Anim.Intro / Stats Opacity: .06699, .50000, .93301; backward sampling identical.\n";
    }
    std::cout << "[PASS] authored numeric Value Curves: Linear, Hold, KeySpline and typed Ease, native engine parity, unsupported/source guards.\n";
    return 0;
}
