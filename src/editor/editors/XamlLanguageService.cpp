#include "aero_studio/editors/XamlLanguageService.hpp"
#include "XamlNameScope.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>

namespace aero_studio {

namespace {

[[nodiscard]] std::string_view TrimSv(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1);
    }
    return s;
}

[[nodiscard]] bool StartsWithIgnoreCase(std::string_view str, std::string_view prefix) noexcept {
    if (prefix.size() > str.size()) return false;
    for (std::size_t i = 0u; i < prefix.size(); ++i) {
        const auto a = static_cast<unsigned char>(str[i]);
        const auto b = static_cast<unsigned char>(prefix[i]);
        if (std::tolower(a) != std::tolower(b)) return false;
    }
    return true;
}

// The runtime resolves a literal XYFocus* through FindName when the tree loads.
// Only index authored UI elements, not styles, resources, or generated template instances.
using FocusTargets = std::map<std::string_view, std::int32_t>;
struct FocusIndex {
    std::unordered_map<std::int32_t, FocusTargets> scopes;

    explicit FocusIndex(const aero::XamlDomDocument& dom) {
        for (const auto& node : dom.Elements()) {
            const auto& tag = node.localName.empty() ? node.rawName : node.localName;
            const auto name = dom.GetAttributeValue(node.id, "x:Name").value_or(
                dom.GetAttributeValue(node.id, "Name").value_or(""));
            if (name.empty() || !aero::IsXamlKnownUIElementType(tag)) continue;
            const auto scope = xaml_ops::NameScopeOf(dom, node.id);
            bool resource = false;
            for (const auto* p = &node; p && p->id != scope; p = dom.GetElement(p->parentId)) {
                const auto& parentTag = p->localName.empty() ? p->rawName : p->localName;
                if (parentTag == "ResourceDictionary" || parentTag.find(".Resources") != std::string::npos) {
                    resource = true;
                    break;
                }
            }
            if (resource) continue;
            auto [it, inserted] = scopes[scope].emplace(name, node.id);
            if (!inserted) it->second = -1; // Never navigate to an arbitrary duplicate.
        }
    }

    const FocusTargets& For(const aero::XamlDomDocument& dom, std::int32_t sourceId) {
        return scopes[xaml_ops::NameScopeOf(dom, sourceId)];
    }
};

// Treat bindings and implicit/default focusability as unknown. IsTabStop=false
// is intentional for controls that can still accept directional focus.
[[nodiscard]] bool ExplicitlyUnfocusable(const aero::XamlDomDocument& dom, std::int32_t id) {
    auto valueIs = [&](std::string_view key, std::string_view value) {
        const auto actual = TrimSv(dom.GetAttributeValue(id, key).value_or(""));
        return actual.size() == value.size() && StartsWithIgnoreCase(actual, value);
    };
    return valueIs("Focusable", "False") || valueIs("IsEnabled", "False") ||
           valueIs("Visibility", "Hidden") || valueIs("Visibility", "Collapsed");
}

[[nodiscard]] bool ContainsIgnoreCase(std::string_view str, std::string_view needle) noexcept {
    if (needle.empty()) return true;
    if (needle.size() > str.size()) return false;
    for (std::size_t i = 0u; i + needle.size() <= str.size(); ++i) {
        if (StartsWithIgnoreCase(str.substr(i), needle)) return true;
    }
    return false;
}

[[nodiscard]] std::string StripPrefixSv(std::string_view raw) {
    raw = TrimSv(raw);
    if (const std::size_t colon = raw.rfind(':'); colon != std::string_view::npos) {
        raw = raw.substr(colon + 1u);
    }
    if (const std::size_t dot = raw.rfind('.'); dot != std::string_view::npos) {
        raw = raw.substr(dot + 1u);
    }
    return std::string(TrimSv(raw));
}

[[nodiscard]] std::string UnwrapMarkupType(std::string_view raw) {
    std::string_view t = TrimSv(raw);
    if (t.size() >= 2u && t.front() == '{' && t.back() == '}') {
        t = TrimSv(t.substr(1u, t.size() - 2u));
        if (StartsWithIgnoreCase(t, "x:Type")) {
            t = TrimSv(t.substr(6u));
        } else if (StartsWithIgnoreCase(t, "Type")) {
            t = TrimSv(t.substr(4u));
        }
    }
    return StripPrefixSv(t);
}

[[nodiscard]] std::string ReadUtf8File(const std::filesystem::path& p) {
    std::error_code ec;
    if (!std::filesystem::exists(p, ec) || !std::filesystem::is_regular_file(p, ec)) {
        return {};
    }
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs) return {};
    std::ostringstream oss;
    oss << ifs.rdbuf();
    std::string content = oss.str();
    if (content.size() >= 3u &&
        static_cast<unsigned char>(content[0]) == 0xEFu &&
        static_cast<unsigned char>(content[1]) == 0xBBu &&
        static_cast<unsigned char>(content[2]) == 0xBFu) {
        content.erase(0u, 3u);
    }
    return content;
}

[[nodiscard]] std::size_t LineCol0ToByteOffset(
    std::string_view text,
    std::size_t line0Based,
    std::size_t col0Based) noexcept {
    std::size_t curLine = 0u;
    std::size_t i = 0u;
    while (i < text.size() && curLine < line0Based) {
        if (text[i] == '\n') {
            ++curLine;
        }
        ++i;
    }
    std::size_t col = 0u;
    while (i < text.size() && col < col0Based && text[i] != '\n' && text[i] != '\r') {
        ++i;
        ++col;
    }
    return i;
}

[[nodiscard]] const char* PropKindToString(aero::XamlSemanticPropKind kind) noexcept {
    using K = aero::XamlSemanticPropKind;
    switch (kind) {
        case K::Float: return "Float";
        case K::Int: return "Int";
        case K::Bool: return "Bool";
        case K::String: return "String";
        case K::Brush: return "Brush";
        case K::Thickness: return "Thickness";
        case K::CornerRadius: return "CornerRadius";
        case K::Enum: return "Enum";
        case K::Object: return "Object";
        case K::Unknown:
        default: return "String";
    }
}

[[nodiscard]] aero::XamlSemanticPropKind InferFallbackPropKind(
    std::string_view targetType,
    std::string_view propName) {
    if (aero::IsXamlBrushPropertyFor(targetType, propName) ||
        propName == "CaretBrush" || propName == "SelectionBrush" || propName == "ShadowColor") {
        return aero::XamlSemanticPropKind::Brush;
    }
    if (aero::IsXamlThicknessPropertyFor(targetType, propName)) {
        return aero::XamlSemanticPropKind::Thickness;
    }
    if (aero::IsXamlCornerRadiusPropertyFor(targetType, propName)) return aero::XamlSemanticPropKind::CornerRadius;
    if (!aero::LookupXamlEnumTypeFor(targetType, propName).empty() ||
        propName == "FontWeight" || propName == "FontStyle" ||
        propName == "FlowDirection" || propName == "BlendMode" ||
        propName == "Cursor" || propName == "HorizontalScrollBarVisibility" ||
        propName == "VerticalScrollBarVisibility" || propName == "StrokeStartLineCap" ||
        propName == "StrokeEndLineCap" || propName == "StrokeDashCap") {
        return aero::XamlSemanticPropKind::Enum;
    }
    if (aero::IsXamlBoolPropertyFor(targetType, propName) ||
        propName == "LastChildFill" || propName == "ShowGridLines" ||
        propName == "CanContentScroll" || propName == "IsIndeterminate" ||
        propName == "AcceptsReturn" || propName == "IsSnapToTickEnabled" ||
        propName == "IsEditable" || propName == "Inside") {
        return aero::XamlSemanticPropKind::Bool;
    }
    if (aero::IsXamlIntPropertyFor(targetType, propName) ||
        propName == "Rows" || propName == "Columns" || propName == "FirstColumn" ||
        propName == "MaxLines" || propName == "MaxLength") {
        return aero::XamlSemanticPropKind::Int;
    }
    if (aero::IsXamlFloatPropertyFor(targetType, propName) ||
        propName == "RowSpacing" || propName == "ColumnSpacing" ||
        propName == "ItemWidth" || propName == "ItemHeight" ||
        propName == "LineHeight" || propName == "CharacterSpacing" ||
        propName == "RadiusX" || propName == "RadiusY" ||
        propName == "X1" || propName == "Y1" || propName == "X2" || propName == "Y2" ||
        propName == "TrimStart" || propName == "TrimEnd" ||
        propName == "TickFrequency" || propName == "Glow" ||
        propName == "BlurRadius" || propName == "OffsetX" || propName == "OffsetY" ||
        propName == "Spread" || propName == "ShadowOpacity") {
        return aero::XamlSemanticPropKind::Float;
    }
    return aero::XamlSemanticPropKind::Unknown;
}

[[nodiscard]] bool EndsWithSv(std::string_view s, std::string_view suffix) noexcept {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

[[nodiscard]] bool IsInternalOrRuntimeOnlyProp(
    std::string_view propName,
    std::string_view typeName) noexcept {
    if (propName.empty() || propName.front() == '_') return true;
    if (EndsWithSv(propName, "Box") || EndsWithSv(propName, "Epoch")) return true;
    if (typeName == "handle" || EndsWithSv(typeName, "[]") ||
        typeName.find('<') != std::string_view::npos) {
        return true;
    }
    static const std::unordered_set<std::string_view> kRuntimeOnly = {
        "ActualWidth", "ActualHeight", "DesiredWidth", "DesiredHeight",
        "LayoutX", "LayoutY", "ScrollExtentWidth", "ScrollExtentHeight",
        "ViewportX", "ViewportY", "ViewportWidth", "ViewportHeight",
        "ScreenBoundsWidth", "ScreenBoundsHeight", "ExtentWidth", "ExtentHeight",
        "ScrollableWidth", "ScrollableHeight",
        "ComputedVerticalScrollBarVisibility", "ComputedHorizontalScrollBarVisibility",
        "HorizontalOffset", "VerticalOffset",
        "ContentHorizontalOffset", "ContentVerticalOffset",
        "IsDisposed", "IsFocused", "IsKeyboardFocused", "IsKeyboardFocusWithin",
        "IsMouseOver", "IsPressed", "IsDragging", "IsLoaded",
        "HasContent", "HasHeader", "HasItems", "HasToolTip", "IsSelectionActive",
        "Parent", "TemplatedParent", "VisualParent", "OwnerSelector",
        "ItemsHostPanel", "ItemsPanel",
        "CaretIndex", "SelectionStart", "SelectionLength", "SelectedText",
        "ItemIndex", "AlternationIndex", "IsItemsHost", "LineCount",
        "AmbDepth", "AmbTop", "NextSlot", "K0", "K1", "K2", "K3",
        "V0", "V1", "V2", "V3", "OverflowIdx", "OverflowVals",
        "AmbientResources", "Resources", "VisualStateGroups", "Triggers",
        "Syncing"
    };
    return kRuntimeOnly.count(propName) > 0u;
}

[[nodiscard]] bool IsKnownStringFriendlyObjectProp(std::string_view propName) noexcept {
    return propName == "Content" || propName == "Header" ||
           propName == "ToolTip" || propName == "Tag" ||
           propName == "ItemsSource" || propName == "SelectedItem" ||
           propName == "SelectedValue" || propName == "CommandParameter";
}

[[nodiscard]] bool IsKnownPointProp(
    std::string_view propName,
    std::string_view typeName) noexcept {
    return typeName == "Point" || propName == "RenderTransformOrigin" ||
           propName == "StartPoint" || propName == "EndPoint" ||
           propName == "Center" || propName == "GradientOrigin";
}

[[nodiscard]] bool IsStructuralXamlTag(std::string_view localTag) noexcept {
    static const std::unordered_set<std::string_view> kStructural = {
        "ResourceDictionary", "Style", "Setter", "ControlTemplate", "DataTemplate",
        "HierarchicalDataTemplate", "ItemsPanelTemplate", "ItemsPresenter",
        "VisualStateGroup", "VisualState", "VisualTransition", "Storyboard",
        "DoubleAnimation", "DoubleAnimationUsingKeyFrames", "LinearDoubleKeyFrame",
        "EasingDoubleKeyFrame", "SplineDoubleKeyFrame", "DiscreteDoubleKeyFrame",
        "ColorAnimation", "ColorAnimationUsingKeyFrames", "LinearColorKeyFrame",
        "EasingColorKeyFrame", "SplineColorKeyFrame", "DiscreteColorKeyFrame",
        "ObjectAnimationUsingKeyFrames", "DiscreteObjectKeyFrame",
        "Trigger", "DataTrigger", "MultiTrigger", "MultiDataTrigger", "EventTrigger",
        "Condition", "BeginStoryboard", "StopStoryboard", "PauseStoryboard", "ResumeStoryboard",
        "SineEase", "CubicEase", "QuadraticEase", "QuarticEase", "QuinticEase",
        "CircleEase", "ExponentialEase", "BackEase", "BounceEase", "ElasticEase", "PowerEase",
        "Binding", "MultiBinding", "PriorityBinding", "StaticResource", "DynamicResource",
        "SolidColorBrush", "LinearGradientBrush", "RadialGradientBrush", "ImageBrush",
        "VisualBrush", "ConicGradientBrush", "PlasmaBrush", "SaturationBrush", "GradientStop",
        "ScaleTransform", "RotateTransform", "TranslateTransform", "SkewTransform", "MatrixTransform",
        "TransformGroup", "PlaneProjection", "CompositeTransform3D",
        "RowDefinition", "ColumnDefinition", "Thickness", "CornerRadius", "Color",
        "Double", "String", "Boolean", "Int32", "GridView", "GridViewColumn",
        "PathGeometry", "PathFigure", "LineSegment", "BezierSegment", "ArcSegment", "PolyLineSegment"
    };
    return kStructural.count(localTag) > 0u;
}

[[nodiscard]] bool IsValidSpecialAttributeOnTag(std::string_view localTag, std::string_view localAttr) noexcept {
    if (localAttr == "Name" || localAttr == "Uid" || localAttr == "Tag" || localAttr == "DataContext" ||
        localAttr == "ToolTip" || localAttr == "ContextMenu" || localAttr == "Resources" ||
        localAttr == "FocusVisualStyle" || localAttr == "UseLayoutRounding" || localAttr == "SnapsToDevicePixels") {
        return true;
    }
    if ((localTag == "Window" || localTag == "Page" || localTag == "UserControl") &&
        (localAttr == "Title" || localAttr == "WindowStartupLocation" || localAttr == "ResizeMode" || localAttr == "WindowStyle")) {
        return true;
    }
    if (aero::IsXamlContentControlType(localTag) &&
        (localAttr == "Content" || localAttr == "ContentTemplate" || localAttr == "ContentStringFormat" ||
         localAttr == "Header" || localAttr == "HeaderTemplate" || localAttr == "Command" || localAttr == "CommandParameter")) {
        return true;
    }
    if (aero::IsXamlItemsControlType(localTag) &&
        (localAttr == "ItemsSource" || localAttr == "ItemTemplate" || localAttr == "ItemsPanel" ||
         localAttr == "SelectedItem" || localAttr == "SelectedValue" || localAttr == "SelectedValuePath" ||
         localAttr == "DisplayMemberPath" || localAttr == "AlternationCount")) {
        return true;
    }
    if (localTag == "ResourceDictionary" && localAttr == "Source") return true;
    if (localTag == "Style" && (localAttr == "TargetType" || localAttr == "BasedOn")) return true;
    if (localTag == "Setter" && (localAttr == "Property" || localAttr == "Value" || localAttr == "TargetName")) return true;
    if ((localTag == "ControlTemplate" || localTag == "DataTemplate" || localTag == "HierarchicalDataTemplate") &&
        (localAttr == "TargetType" || localAttr == "DataType" || localAttr == "ItemsSource")) return true;
    if (localTag == "Trigger" && (localAttr == "Property" || localAttr == "Value" || localAttr == "SourceName")) return true;
    if (localTag == "DataTrigger" && (localAttr == "Binding" || localAttr == "Value")) return true;
    if (localTag == "Condition" && (localAttr == "Property" || localAttr == "Binding" || localAttr == "Value" || localAttr == "SourceName")) return true;
    if (localTag == "EventTrigger" && (localAttr == "RoutedEvent" || localAttr == "SourceName")) return true;
    if (localTag == "BeginStoryboard" && (localAttr == "Storyboard" || localAttr == "Name")) return true;
    if (localTag == "VisualTransition" && (localAttr == "From" || localAttr == "To" || localAttr == "GeneratedDuration")) return true;
    if (localTag == "Storyboard" && (localAttr == "RepeatBehavior" || localAttr == "AutoReverse" || localAttr == "BeginTime" || localAttr == "Duration" || localAttr == "SpeedRatio")) return true;
    if ((localTag.find("Animation") != std::string_view::npos) &&
        (localAttr == "From" || localAttr == "To" || localAttr == "By" || localAttr == "Duration" ||
         localAttr == "BeginTime" || localAttr == "AutoReverse" || localAttr == "RepeatBehavior" ||
         localAttr == "FillBehavior" || localAttr == "TargetName" || localAttr == "TargetProperty")) {
        return true;
    }
    if ((localTag.find("KeyFrame") != std::string_view::npos) &&
        (localAttr == "KeyTime" || localAttr == "Value" || localAttr == "KeySpline")) {
        return true;
    }
    if ((localTag.find("Ease") != std::string_view::npos) &&
        (localAttr == "EasingMode" || localAttr == "Amplitude" || localAttr == "Bounces" ||
         localAttr == "Bounciness" || localAttr == "Oscillations" || localAttr == "Springiness" ||
         localAttr == "Exponent" || localAttr == "Power")) {
        return true;
    }
    if (localTag == "RowDefinition" && (localAttr == "Height" || localAttr == "MinHeight" || localAttr == "MaxHeight")) return true;
    if (localTag == "ColumnDefinition" && (localAttr == "Width" || localAttr == "MinWidth" || localAttr == "MaxWidth")) return true;
    if (localTag == "SolidColorBrush" && (localAttr == "Color" || localAttr == "Opacity")) return true;
    if (localTag == "LinearGradientBrush" && (localAttr == "StartPoint" || localAttr == "EndPoint" || localAttr == "MappingMode" || localAttr == "SpreadMethod" || localAttr == "Opacity")) return true;
    if (localTag == "RadialGradientBrush" && (localAttr == "Center" || localAttr == "GradientOrigin" || localAttr == "RadiusX" || localAttr == "RadiusY" || localAttr == "MappingMode" || localAttr == "SpreadMethod" || localAttr == "Opacity")) return true;
    if (localTag == "ImageBrush" && (localAttr == "ImageSource" || localAttr == "Stretch" || localAttr == "TileMode" || localAttr == "Viewport" || localAttr == "ViewportUnits" || localAttr == "Viewbox" || localAttr == "Opacity")) return true;
    if (localTag == "GradientStop" && (localAttr == "Color" || localAttr == "Offset")) return true;
    if (localTag == "ScaleTransform" && (localAttr == "ScaleX" || localAttr == "ScaleY" || localAttr == "CenterX" || localAttr == "CenterY")) return true;
    if (localTag == "RotateTransform" && (localAttr == "Angle" || localAttr == "CenterX" || localAttr == "CenterY")) return true;
    if (localTag == "TranslateTransform" && (localAttr == "X" || localAttr == "Y")) return true;
    if (localTag == "SkewTransform" && (localAttr == "AngleX" || localAttr == "AngleY" || localAttr == "CenterX" || localAttr == "CenterY")) return true;
    if (localTag == "BlurEffect" && (localAttr == "Radius" || localAttr == "KernelType")) return true;
    if (localTag == "DropShadowEffect" && (localAttr == "BlurRadius" || localAttr == "ShadowDepth" || localAttr == "Direction" || localAttr == "Color" || localAttr == "Opacity")) return true;
    return false;
}

[[nodiscard]] bool IsKnownAttachedProperty(std::string_view owner, std::string_view prop) noexcept {
    if (owner == "Grid" && (prop == "Row" || prop == "Column" || prop == "RowSpan" || prop == "ColumnSpan" || prop == "IsSharedSizeScope")) {
        return true;
    }
    if (owner == "Canvas" && (prop == "Left" || prop == "Top" || prop == "Right" || prop == "Bottom" || prop == "ZIndex")) {
        return true;
    }
    if (owner == "DockPanel" && prop == "Dock") return true;
    if (owner == "Panel" && prop == "ZIndex") return true;
    if (owner == "Storyboard" && (prop == "TargetName" || prop == "TargetProperty")) return true;
    if (owner == "ScrollViewer" &&
        (prop == "HorizontalScrollBarVisibility" || prop == "VerticalScrollBarVisibility" ||
         prop == "CanContentScroll" || prop == "PanningMode")) {
        return true;
    }
    if (owner == "ToolTipService" || owner == "VirtualizingPanel" || owner == "TextElement" ||
        owner == "TextOptions" || owner == "RenderOptions" || owner == "KeyboardNavigation") {
        return true;
    }
    return false;
}

// Extracts StaticResource or DynamicResource key if value starts with `{StaticResource ...}` / `{DynamicResource ...}`
[[nodiscard]] bool ExtractResourceMarkupKey(
    std::string_view rawVal,
    bool& outIsStatic,
    std::string& outKey) {
    std::string_view t = TrimSv(rawVal);
    if (t.size() < 4u || t.front() != '{' || t.back() != '}') return false;
    t = TrimSv(t.substr(1u, t.size() - 2u));
    if (StartsWithIgnoreCase(t, "StaticResource")) {
        outIsStatic = true;
        t = TrimSv(t.substr(14u));
    } else if (StartsWithIgnoreCase(t, "DynamicResource")) {
        outIsStatic = false;
        t = TrimSv(t.substr(15u));
    } else {
        return false;
    }
    if (StartsWithIgnoreCase(t, "ResourceKey=")) {
        t = TrimSv(t.substr(12u));
    }
    if (t.size() >= 2u && ((t.front() == '\'' && t.back() == '\'') || (t.front() == '"' && t.back() == '"'))) {
        t = t.substr(1u, t.size() - 2u);
    }
    const std::size_t comma = t.find(',');
    if (comma != std::string_view::npos) {
        t = TrimSv(t.substr(0u, comma));
    }
    if (t.empty()) return false;
    outKey = std::string(t);
    return true;
}

} // namespace

XamlLanguageService::XamlLanguageService() {
    std::filesystem::path stdlibDir;
    std::filesystem::path studioRootDir;
#ifdef AEROGUI_STDLIB_DIR
    stdlibDir = std::filesystem::path(AEROGUI_STDLIB_DIR);
#endif
#ifdef AEROSTUDIO_ROOT_DIR
    studioRootDir = std::filesystem::path(AEROSTUDIO_ROOT_DIR);
#endif
    RebuildSchema(stdlibDir, studioRootDir);
}

void XamlLanguageService::SeedBuiltinEnumsAndTags() {
    enumMembersByType_["HorizontalAlignment"] = {"Stretch", "Left", "Center", "Right"};
    enumMembersByType_["VerticalAlignment"] = {"Stretch", "Top", "Center", "Bottom"};
    enumMembersByType_["Visibility"] = {"Visible", "Hidden", "Collapsed"};
    enumMembersByType_["Orientation"] = {"Horizontal", "Vertical"};
    enumMembersByType_["Stretch"] = {"None", "Fill", "Uniform", "UniformToFill"};
    enumMembersByType_["StretchDirection"] = {"UpOnly", "DownOnly", "Both"};
    enumMembersByType_["FontWeight"] = {"Normal", "Medium", "SemiBold", "Bold", "Light", "ExtraBold"};
    enumMembersByType_["FontStyle"] = {"Normal", "Italic", "Oblique"};
    enumMembersByType_["TextAlignment"] = {"Left", "Center", "Right", "Justify"};
    enumMembersByType_["TextWrapping"] = {"NoWrap", "Wrap", "WrapWithOverflow"};
    enumMembersByType_["TextTrimming"] = {"None", "CharacterEllipsis", "WordEllipsis"};
    enumMembersByType_["Dock"] = {"Left", "Top", "Right", "Bottom"};
    enumMembersByType_["ClickMode"] = {"Release", "Press", "Hover"};
    enumMembersByType_["SelectionMode"] = {"Single", "Multiple", "Extended"};
    enumMembersByType_["ScrollBarVisibility"] = {"Disabled", "Auto", "Hidden", "Visible"};
    enumMembersByType_["TabStripPlacement"] = {"Top", "Bottom", "Left", "Right"};
    enumMembersByType_["ExpandDirection"] = {"Down", "Up", "Left", "Right"};
    enumMembersByType_["FlowDirection"] = {"LeftToRight", "RightToLeft"};
    enumMembersByType_["BlendingMode"] = {"Normal", "Multiply", "Screen", "Additive"};
    enumMembersByType_["CursorKind"] = {"Arrow", "Hand", "IBeam", "Cross", "SizeWE", "SizeNS", "SizeNWSE", "SizeNESW", "SizeAll", "Wait", "No"};
    enumMembersByType_["PenLineCap"] = {"Flat", "Round", "Square", "Triangle"};

    static const char* const kCoreTags[] = {
        "Window", "Page", "UserControl", "ResourceDictionary",
        "Grid", "StackPanel", "DockPanel", "WrapPanel", "UniformGrid", "Canvas",
        "Border", "BoxShadow", "ScrollViewer", "Viewbox", "Popup",
        "TextBlock", "Label", "Button", "RepeatButton", "ToggleButton", "CheckBox", "RadioButton",
        "TextBox", "PasswordBox", "Slider", "ProgressBar", "ScrollBar", "NumericScrubber", "Track", "Thumb",
        "ComboBox", "ComboBoxItem", "ListBox", "ListBoxItem", "ListView", "ListViewItem",
        "TabControl", "TabItem", "TreeView", "TreeViewItem", "Menu", "MenuItem", "ContextMenu",
        "ToolBar", "StatusBar", "StatusBarItem", "Expander", "GroupBox", "Separator", "GridSplitter",
        "Image", "RenderTargetView", "Path", "Rectangle", "Ellipse", "Line", "Polygon", "Polyline",
        "MotionView", "ContentPresenter", "ItemsPresenter",
        "ScrollContentPresenter", "CustomDrawElement",
        "Style", "Setter", "ControlTemplate", "DataTemplate",
        "SolidColorBrush", "LinearGradientBrush", "RadialGradientBrush", "GradientStop",
        "VisualStateGroup", "VisualState", "VisualTransition", "Storyboard",
        "DoubleAnimation", "DoubleAnimationUsingKeyFrames", "LinearDoubleKeyFrame",
        "EasingDoubleKeyFrame", "SplineDoubleKeyFrame", "ColorAnimationUsingKeyFrames",
        "ObjectAnimationUsingKeyFrames", "DiscreteObjectKeyFrame",
        "Trigger", "DataTrigger"
    };
    for (const char* t : kCoreTags) {
        discoveredTypes_.insert(t);
    }
}

void XamlLanguageService::IngestEnumMembersFromSource(std::string_view content) {
    std::size_t pos = 0u;
    while (pos < content.size()) {
        const std::size_t enumKw = content.find("public enum ", pos);
        if (enumKw == std::string_view::npos) break;
        std::size_t nameStart = enumKw + 12u;
        while (nameStart < content.size() && std::isspace(static_cast<unsigned char>(content[nameStart]))) {
            ++nameStart;
        }
        std::size_t nameEnd = nameStart;
        while (nameEnd < content.size() &&
               (std::isalnum(static_cast<unsigned char>(content[nameEnd])) || content[nameEnd] == '_')) {
            ++nameEnd;
        }
        const std::size_t openBrace = content.find('{', nameEnd);
        if (nameEnd == nameStart || openBrace == std::string_view::npos) {
            pos = enumKw + 12u;
            continue;
        }
        const std::size_t closeBrace = content.find('}', openBrace + 1u);
        if (closeBrace == std::string_view::npos) {
            break;
        }
        const std::string enumName(content.substr(nameStart, nameEnd - nameStart));
        std::string_view body = content.substr(openBrace + 1u, closeBrace - openBrace - 1u);
        std::vector<std::string> members;
        std::istringstream iss{std::string(body)};
        std::string line;
        while (std::getline(iss, line)) {
            std::string_view tl = TrimSv(line);
            if (const std::size_t cmt = tl.find("//"); cmt != std::string_view::npos) {
                tl = TrimSv(tl.substr(0u, cmt));
            }
            if (tl.empty()) continue;
            std::size_t s = 0u;
            while (s < tl.size()) {
                const std::size_t comma = tl.find(',', s);
                std::string_view item = TrimSv(comma == std::string_view::npos ? tl.substr(s) : tl.substr(s, comma - s));
                if (const std::size_t eq = item.find('='); eq != std::string_view::npos) {
                    item = TrimSv(item.substr(0u, eq));
                }
                if (!item.empty() && (std::isalpha(static_cast<unsigned char>(item.front())) || item.front() == '_')) {
                    bool valid = true;
                    for (char ch : item) {
                        if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_') {
                            valid = false;
                            break;
                        }
                    }
                    if (valid) members.emplace_back(item);
                }
                if (comma == std::string_view::npos) break;
                s = comma + 1u;
            }
        }
        if (!members.empty()) {
            enumMembersByType_[enumName] = std::move(members);
        }
        pos = closeBrace + 1u;
    }
}

void XamlLanguageService::IngestClassNamesFromSource(std::string_view content) {
    std::istringstream iss{std::string(content)};
    std::string line;
    while (std::getline(iss, line)) {
        std::string_view t = TrimSv(line);
        if (const std::size_t cmt = t.find("//"); cmt != std::string_view::npos) {
            t = TrimSv(t.substr(0u, cmt));
        }
        if (t.empty() || !StartsWithIgnoreCase(t, "public ")) continue;
        const std::size_t clsKw = t.find("class ");
        if (clsKw == std::string_view::npos) continue;
        if (t.find("static class ") != std::string_view::npos) continue;
        std::string_view rest = TrimSv(t.substr(clsKw + 6u));
        std::size_t end = 0u;
        while (end < rest.size() && (std::isalnum(static_cast<unsigned char>(rest[end])) || rest[end] == '_')) {
            ++end;
        }
        if (end > 0u) {
            discoveredTypes_.emplace(rest.substr(0u, end));
        }
    }
}

void XamlLanguageService::IngestReadOnlyPropsFromSource(std::string_view content) {
    std::string currentClass;
    int braceDepth = 0;
    int classBraceDepth = -1;

    std::string pendingProp;
    int pendingPropDepth = -1;
    bool pendingSawGet = false;
    bool pendingSawSet = false;

    auto containsWord = [](std::string_view hay, std::string_view word) -> bool {
        std::size_t pos = 0u;
        while ((pos = hay.find(word, pos)) != std::string_view::npos) {
            const bool leftOk = (pos == 0u) ||
                (!std::isalnum(static_cast<unsigned char>(hay[pos - 1u])) && hay[pos - 1u] != '_');
            const std::size_t after = pos + word.size();
            const bool rightOk = (after >= hay.size()) ||
                (!std::isalnum(static_cast<unsigned char>(hay[after])) && hay[after] != '_');
            if (leftOk && rightOk) return true;
            pos = after;
        }
        return false;
    };

    std::istringstream iss{std::string(content)};
    std::string line;
    while (std::getline(iss, line)) {
        std::string_view t = TrimSv(line);
        if (const std::size_t cmt = t.find("//"); cmt != std::string_view::npos) {
            t = TrimSv(t.substr(0u, cmt));
        }
        if (t.empty()) continue;

        if (currentClass.empty()) {
            if (t.find("class ") != std::string_view::npos &&
                (StartsWithIgnoreCase(t, "public ") || StartsWithIgnoreCase(t, "internal "))) {
                const std::size_t clsKw = t.find("class ");
                std::string_view rest = TrimSv(t.substr(clsKw + 6u));
                std::size_t nameEnd = 0u;
                while (nameEnd < rest.size() &&
                       (std::isalnum(static_cast<unsigned char>(rest[nameEnd])) || rest[nameEnd] == '_')) {
                    ++nameEnd;
                }
                if (nameEnd > 0u) {
                    currentClass = std::string(rest.substr(0u, nameEnd));
                    classBraceDepth = braceDepth + 1;
                }
            }
        } else if (!pendingProp.empty()) {
            if (containsWord(t, "get")) pendingSawGet = true;
            if (containsWord(t, "set")) pendingSawSet = true;
        } else if (braceDepth == classBraceDepth && StartsWithIgnoreCase(t, "public ")) {
            std::string_view rest = TrimSv(t.substr(7u));
            const bool isReadonlyField = StartsWithIgnoreCase(rest, "readonly ");
            if (isReadonlyField) {
                rest = TrimSv(rest.substr(9u));
            }
            if (!StartsWithIgnoreCase(rest, "static ") &&
                !StartsWithIgnoreCase(rest, "const ") &&
                !StartsWithIgnoreCase(rest, "event ") &&
                !StartsWithIgnoreCase(rest, "override ") &&
                !StartsWithIgnoreCase(rest, "virtual ")) {
                const std::size_t sp = rest.find(' ');
                if (sp != std::string_view::npos) {
                    std::string_view afterType = TrimSv(rest.substr(sp + 1u));
                    std::size_t nEnd = 0u;
                    while (nEnd < afterType.size() &&
                           (std::isalnum(static_cast<unsigned char>(afterType[nEnd])) || afterType[nEnd] == '_')) {
                        ++nEnd;
                    }
                    if (nEnd > 0u) {
                        const std::string pName(afterType.substr(0u, nEnd));
                        std::string_view tail = TrimSv(afterType.substr(nEnd));
                        if (isReadonlyField && (tail.empty() || tail.front() == ';' || tail.front() == '=')) {
                            readOnlyPropsByType_[currentClass].insert(pName);
                        } else if (!tail.empty() && tail.front() == '{') {
                            // Property declaration block
                            pendingProp = pName;
                            pendingPropDepth = braceDepth;
                            pendingSawGet = containsWord(tail, "get");
                            pendingSawSet = containsWord(tail, "set");
                        }
                    }
                }
            }
        }

        for (char c : t) {
            if (c == '{') {
                ++braceDepth;
            } else if (c == '}') {
                --braceDepth;
                if (!pendingProp.empty() && braceDepth <= pendingPropDepth) {
                    if (pendingSawGet && !pendingSawSet && !currentClass.empty()) {
                        readOnlyPropsByType_[currentClass].insert(pendingProp);
                    }
                    pendingProp.clear();
                    pendingPropDepth = -1;
                    pendingSawGet = false;
                    pendingSawSet = false;
                }
                if (!currentClass.empty() && braceDepth < classBraceDepth) {
                    currentClass.clear();
                    classBraceDepth = -1;
                }
            }
        }
    }
}

void XamlLanguageService::IngestRawScriptSource(std::string_view rsContent) {
    if (rsContent.empty()) return;
    schema_.IngestRawScriptSource(rsContent);
    IngestEnumMembersFromSource(rsContent);
    IngestClassNamesFromSource(rsContent);
    IngestReadOnlyPropsFromSource(rsContent);
}

void XamlLanguageService::FinalizeSchema() {
    schema_.FinalizeHierarchy();
    knownTagNames_.clear();
    knownTagNames_.reserve(discoveredTypes_.size());
    for (const auto& name : discoveredTypes_) {
        if (const auto* ti = schema_.FindType(name)) {
            if (ti->isEnum) continue;
            if (ti->isUIElement || ti->isControl || ti->isPanel || ti->isShape ||
                IsStructuralXamlTag(name) || aero::IsXamlKnownUIElementType(name) ||
                aero::IsXamlNonUIElementType(name)) {
                knownTagNames_.push_back(name);
            }
        } else if (IsStructuralXamlTag(name) || aero::IsXamlKnownUIElementType(name) ||
                   aero::IsXamlNonUIElementType(name)) {
            knownTagNames_.push_back(name);
        }
    }
    std::sort(knownTagNames_.begin(), knownTagNames_.end());
    knownTagNames_.erase(std::unique(knownTagNames_.begin(), knownTagNames_.end()), knownTagNames_.end());
}

void XamlLanguageService::RebuildSchema(
    const std::filesystem::path& stdlibDir,
    const std::filesystem::path& studioRootDir,
    const std::filesystem::path& projectRootDir,
    const std::vector<XamlScriptSourceRef>& extraScripts) {
    if (!stdlibDir.empty()) cachedStdlibDir_ = stdlibDir;
    if (!studioRootDir.empty()) cachedStudioRootDir_ = studioRootDir;

    auto ingestDirRecursive = [this](const std::filesystem::path& root) {
        std::error_code ec;
        if (root.empty() || !std::filesystem::exists(root, ec)) return;
        for (auto it = std::filesystem::recursive_directory_iterator(
                 root, std::filesystem::directory_options::skip_permission_denied, ec);
             !ec && it != std::filesystem::recursive_directory_iterator();
             it.increment(ec)) {
            if (it->is_directory(ec)) {
                const std::string dirName = it->path().filename().string();
                if (dirName == ".aerocache" || dirName == ".git" || dirName == "build" || dirName == "entities") {
                    it.disable_recursion_pending();
                }
                continue;
            }
            if (!it->is_regular_file(ec)) continue;
            const auto ext = it->path().extension().string();
            if (ext == ".rs" || ext == ".rscript") {
                const std::string src = ReadUtf8File(it->path());
                if (!src.empty()) {
                    IngestRawScriptSource(src);
                }
            }
        }
    };

    struct BaseSchemaCacheEntry {
        aero::XamlSemanticSchema schema;
        std::unordered_map<std::string, std::vector<std::string>> enumMembersByType;
        std::unordered_map<std::string, std::unordered_set<std::string>> readOnlyPropsByType;
        std::unordered_set<std::string> discoveredTypes;
        std::vector<std::string> knownTagNames;
    };
    static std::mutex s_baseCacheMutex;
    static std::unordered_map<std::string, BaseSchemaCacheEntry> s_baseCache;

    const std::string baseKey = cachedStdlibDir_.generic_string() + "|" + cachedStudioRootDir_.generic_string();
    bool loadedFromBaseCache = false;
    {
        std::lock_guard<std::mutex> lock(s_baseCacheMutex);
        if (const auto it = s_baseCache.find(baseKey); it != s_baseCache.end()) {
            schema_ = it->second.schema;
            enumMembersByType_ = it->second.enumMembersByType;
            readOnlyPropsByType_ = it->second.readOnlyPropsByType;
            discoveredTypes_ = it->second.discoveredTypes;
            knownTagNames_ = it->second.knownTagNames;
            loadedFromBaseCache = true;
        }
    }

    if (!loadedFromBaseCache) {
        schema_ = aero::XamlSemanticSchema{};
        enumMembersByType_.clear();
        readOnlyPropsByType_.clear();
        discoveredTypes_.clear();
        SeedBuiltinEnumsAndTags();

        ingestDirRecursive(cachedStdlibDir_);
        if (!cachedStdlibDir_.empty()) {
            // Motion is an official package, no longer part of the base UI library.
            ingestDirRecursive(cachedStdlibDir_.parent_path() / "packages" / "Aero.UI.Motion" / "src");
        }

        if (!cachedStudioRootDir_.empty()) {
            ingestDirRecursive(cachedStudioRootDir_ / "packages" / "Aero.UI.Workbench" / "src");
        }

        FinalizeSchema();

        std::lock_guard<std::mutex> lock(s_baseCacheMutex);
        if (s_baseCache.size() >= 8u && s_baseCache.find(baseKey) == s_baseCache.end()) {
            s_baseCache.clear();
        }
        s_baseCache[baseKey] = BaseSchemaCacheEntry{
            schema_,
            enumMembersByType_,
            readOnlyPropsByType_,
            discoveredTypes_,
            knownTagNames_,
        };
    }

    if (!projectRootDir.empty() || !extraScripts.empty()) {
        if (!projectRootDir.empty()) {
            ingestDirRecursive(projectRootDir);
        }
        for (const auto& sc : extraScripts) {
            IngestRawScriptSource(sc.content);
        }
        FinalizeSchema();
    }
}

void XamlLanguageService::IngestProjectScripts(const std::vector<XamlScriptSourceRef>& scripts) {
    for (const auto& sc : scripts) {
        IngestRawScriptSource(sc.content);
    }
    FinalizeSchema();
}

void XamlLanguageService::IngestProjectScriptsMap(
    const std::unordered_map<std::string, std::string>& scriptBuffersByPath) {
    for (const auto& [path, code] : scriptBuffersByPath) {
        (void)path;
        IngestRawScriptSource(code);
    }
    FinalizeSchema();
}

std::string XamlLanguageService::GetEnumOptionsCsv(
    std::string_view targetType,
    std::string_view propName) const {
    aero::ScopedXamlSemanticSchema guard(&schema_);
    std::string enumType;
    if (propName == "FontWeight") enumType = "FontWeight";
    else if (propName == "FontStyle") enumType = "FontStyle";
    else if (propName == "FlowDirection") enumType = "FlowDirection";
    else if (propName == "BlendMode") enumType = "BlendingMode";
    else if (propName == "Cursor") enumType = "CursorKind";
    else if (propName == "HorizontalScrollBarVisibility" || propName == "VerticalScrollBarVisibility") enumType = "ScrollBarVisibility";
    else if (propName == "StrokeStartLineCap" || propName == "StrokeEndLineCap" || propName == "StrokeDashCap") enumType = "PenLineCap";
    else if (propName == "DockPanel.Dock" || propName == "Dock") enumType = "Dock";
    else {
        enumType = aero::LookupXamlEnumTypeFor(targetType, propName);
        if (enumType.empty()) {
            if (const auto* pi = schema_.FindProperty(targetType, propName);
                pi != nullptr && pi->kind == aero::XamlSemanticPropKind::Enum) {
                enumType = pi->typeName;
            }
        }
    }
    if (enumType.empty()) return {};
    const auto it = enumMembersByType_.find(enumType);
    if (it == enumMembersByType_.end() || it->second.empty()) return {};
    std::string csv;
    for (std::size_t i = 0u; i < it->second.size(); ++i) {
        if (i > 0u) csv.push_back(',');
        csv += it->second[i];
    }
    return csv;
}

bool XamlLanguageService::IsInspectorEditableProperty(
    std::string_view propName,
    std::string_view kindStr,
    std::string_view typeName) noexcept {
    if (IsInternalOrRuntimeOnlyProp(propName, typeName)) {
        return false;
    }
    // Non-scalar / complex object types cannot be meaningfully edited in a plain text input
    // (templates, visual children, collections, effects, 3D projections, focus links, etc.).
    if (kindStr == "Object" || kindStr == "Unknown") {
        return false;
    }
    // Exclude redundant aliases, code-only / binding-only / rarely-used 3D noise from default Inspector list
    static const std::unordered_set<std::string_view> kInspectorExcluded = {
        "Name", "Uid", "ZIndex", "Placeholder",
        "Rotation3DX", "Rotation3DY", "Rotation3DZ",
        "Translation3DX", "Translation3DY", "Translation3DZ", "CameraDistance",
        "ContentSource",
        "EstimatedItemWidth", "EstimatedItemHeight", "AlternationCount",
        "IsVirtualizing", "TargetName", "WindowTitle", "TextDecorations",
        "Decorations"
    };
    if (kInspectorExcluded.count(propName) > 0u) {
        return false;
    }
    return true;
}

std::optional<bool> XamlLanguageService::DefaultTabStop(std::string_view tagName) const {
    const auto* type = schema_.FindType(tagName);
    const auto* prop = schema_.FindProperty(tagName, "IsTabStop");
    if (!type || !type->isControl || !prop || !prop->writable ||
        prop->kind != aero::XamlSemanticPropKind::Bool) return std::nullopt;
    // Control defaults to true. UserControl and Page opt out in their constructors.
    std::unordered_set<std::string_view> visited;
    while (type && visited.insert(type->name).second) {
        if (type->name == "UserControl" || type->name == "Page") return false;
        type = schema_.FindType(type->baseTypeName);
    }
    return true;
}

XamlReflectedTypeSchema XamlLanguageService::InspectTypeSchema(std::string_view tagName) const {
    aero::ScopedXamlSemanticSchema guard(&schema_);
    XamlReflectedTypeSchema out;
    out.tagName = StripPrefixSv(tagName);

    std::unordered_map<std::string, XamlReflectedProperty> propMap;
    std::unordered_set<std::string> eventSet;
    std::unordered_set<std::string> inheritedReadOnly;

    if (const auto* ti = schema_.FindType(out.tagName)) {
        out.contentProperty = ti->contentProperty;
        std::string cur = ti->name;
        std::unordered_set<std::string> visited;
        while (!cur.empty() && visited.insert(cur).second) {
            if (!out.baseChain.empty()) out.baseChain += " : ";
            out.baseChain += cur;
            if (const auto roIt = readOnlyPropsByType_.find(cur); roIt != readOnlyPropsByType_.end()) {
                inheritedReadOnly.insert(roIt->second.begin(), roIt->second.end());
            }
            const auto* curInfo = schema_.FindType(cur);
            if (!curInfo) break;
            cur = curInfo->baseTypeName;
        }
        for (const auto& [pName, pInfo] : ti->properties) {
            if (!pInfo.writable) continue;
            if (inheritedReadOnly.count(pName) > 0u) continue;
            if (IsInternalOrRuntimeOnlyProp(pName, pInfo.typeName)) continue;
            if (pName == "IsTabStop" && !DefaultTabStop(out.tagName).has_value()) continue;

            XamlReflectedProperty rp;
            rp.name = pName;
            rp.typeName = pInfo.typeName;
            rp.writable = pInfo.writable;
            rp.defaultBindingMode = aero::ResolveDefaultBindingMode(out.tagName, pName);

            if (IsKnownPointProp(pName, pInfo.typeName)) {
                rp.kindStr = "Point";
            } else {
                aero::XamlSemanticPropKind effectiveKind = pInfo.kind;
                if (pName == "FontWeight" || pName == "FontStyle" ||
                    pName == "FlowDirection" || pName == "BlendMode" ||
                    pName == "StrokeStartLineCap" || pName == "StrokeEndLineCap" ||
                    pName == "StrokeDashCap") {
                    effectiveKind = aero::XamlSemanticPropKind::Enum;
                } else if (effectiveKind == aero::XamlSemanticPropKind::Object ||
                           effectiveKind == aero::XamlSemanticPropKind::Unknown) {
                    const auto inferred = InferFallbackPropKind(out.tagName, pName);
                    if (inferred != aero::XamlSemanticPropKind::Unknown) {
                        effectiveKind = inferred;
                    } else if (IsKnownStringFriendlyObjectProp(pName)) {
                        effectiveKind = aero::XamlSemanticPropKind::String;
                    } else {
                        effectiveKind = aero::XamlSemanticPropKind::Object;
                    }
                }
                rp.kindStr = PropKindToString(effectiveKind);
                if (effectiveKind == aero::XamlSemanticPropKind::Enum) {
                    rp.enumOptionsCsv = GetEnumOptionsCsv(out.tagName, pName);
                }
            }
            rp.inspectorVisible = IsInspectorEditableProperty(rp.name, rp.kindStr, rp.typeName);
            propMap[rp.name] = std::move(rp);
        }
        for (const auto& ev : ti->events) {
            eventSet.insert(ev);
        }
    } else {
        out.baseChain = out.tagName;
    }

    // Ensure core AeroGUI2 direct UI properties for this tag are always reflected cleanly
    static const char* const kCommonCandidates[] = {
        "Width", "Height", "MinWidth", "MaxWidth", "MinHeight", "MaxHeight",
        "Margin", "Padding", "HorizontalAlignment", "VerticalAlignment",
        "HorizontalContentAlignment", "VerticalContentAlignment",
        "Visibility", "Opacity", "IsEnabled", "IsHitTestVisible", "ClipToBounds",
        "Background", "Foreground", "BorderBrush", "BorderThickness", "CornerRadius",
        "Text", "Content", "Header", "PlaceholderText", "FontFamily", "FontSize", "FontWeight", "FontStyle",
        "TextAlignment", "TextWrapping", "TextTrimming", "LineHeight", "CharacterSpacing", "MaxLines",
        "Orientation", "Spacing", "RowSpacing", "ColumnSpacing", "ShowGridLines",
        "ItemWidth", "ItemHeight", "Rows", "Columns", "FirstColumn", "LastChildFill",
        "Stretch", "StretchDirection", "Source",
        "Data", "Points", "Fill", "Stroke", "StrokeThickness", "StrokeDashArray",
        "StrokeStartLineCap", "StrokeEndLineCap", "TrimStart", "TrimEnd",
        "RadiusX", "RadiusY", "X1", "Y1", "X2", "Y2",
        "Minimum", "Maximum", "Value", "SmallChange", "LargeChange",
        "IsIndeterminate", "TickFrequency", "IsSnapToTickEnabled",
        "IsChecked", "GroupName", "IsExpanded", "ExpandDirection", "IsSelected",
        "IsReadOnly", "AcceptsReturn", "MaxLength", "PasswordChar",
        "ItemsSource", "SelectedIndex", "SelectedItem", "DisplayMemberPath", "SelectedValuePath",
        "SelectionMode", "IsEditable", "TabStripPlacement",
        "HorizontalScrollBarVisibility", "VerticalScrollBarVisibility", "CanContentScroll",
        "ToolTip", "Cursor", "BlendMode", "Glow", "Tag", "FlowDirection", "Title",
        "RenderTransform", "RenderTransformOrigin", "Style", "Command", "CommandParameter"
    };
    for (const char* cand : kCommonCandidates) {
        if (propMap.count(cand) > 0u) continue;
        const bool valid = aero::IsXamlDirectUIPropertyFor(out.tagName, cand) ||
                           IsValidSpecialAttributeOnTag(out.tagName, cand);
        if (!valid) continue;
        XamlReflectedProperty rp;
        rp.name = cand;
        if (IsKnownPointProp(cand, {})) {
            rp.kindStr = "Point";
            rp.typeName = "Point";
        } else if (std::string_view(cand) == "RenderTransform" ||
                   std::string_view(cand) == "Style" ||
                   std::string_view(cand) == "Command") {
            rp.kindStr = "Object";
            rp.typeName = cand;
        } else {
            auto kind = InferFallbackPropKind(out.tagName, cand);
            if (kind == aero::XamlSemanticPropKind::Unknown) {
                kind = aero::XamlSemanticPropKind::String;
            }
            rp.kindStr = PropKindToString(kind);
            rp.typeName = rp.kindStr;
            if (kind == aero::XamlSemanticPropKind::Enum) {
                rp.enumOptionsCsv = GetEnumOptionsCsv(out.tagName, cand);
            }
        }
        rp.writable = true;
        rp.defaultBindingMode = aero::ResolveDefaultBindingMode(out.tagName, cand);
        rp.inspectorVisible = IsInspectorEditableProperty(rp.name, rp.kindStr, rp.typeName);
        propMap[rp.name] = std::move(rp);
    }

    // Curated routed events for the tag
    eventSet.insert("Loaded");
    eventSet.insert("MouseEnter");
    eventSet.insert("MouseLeave");
    if (out.tagName == "Button" || out.tagName == "RepeatButton" || out.tagName == "MenuItem" ||
        aero::IsXamlToggleButtonType(out.tagName)) {
        eventSet.insert("Click");
    }
    if (aero::IsXamlToggleButtonType(out.tagName)) {
        eventSet.insert("Checked");
        eventSet.insert("Unchecked");
    }
    if (aero::IsXamlRangeBaseType(out.tagName) || out.tagName == "NumericScrubber") {
        eventSet.insert("ValueChanged");
    }
    if (out.tagName == "TextBox" || out.tagName == "PasswordBox" || out.tagName == "CodeEditorView") {
        eventSet.insert("TextChanged");
    }
    if (aero::IsXamlSelectorType(out.tagName) || out.tagName == "TreeView") {
        eventSet.insert("SelectionChanged");
    }
    auto addTagProp = [&](const char* name, const char* kindStr, const char* typeName, const char* enumCsv) {
        if (propMap.count(name) > 0u) return;
        XamlReflectedProperty rp;
        rp.name = name;
        rp.kindStr = kindStr;
        rp.typeName = typeName;
        rp.enumOptionsCsv = enumCsv;
        rp.writable = true;
        rp.inspectorVisible = true;
        rp.defaultBindingMode = aero::ResolveDefaultBindingMode(out.tagName, name);
        propMap[name] = std::move(rp);
    };
    addTagProp("ToolTip", "String", "string", "");
    addTagProp("Cursor", "Enum", "CursorKind", "Arrow,Hand,IBeam,Cross,SizeWE,SizeNS,SizeNWSE,SizeNESW,SizeAll,Wait,No");
    addTagProp("BlendMode", "Enum", "BlendingMode", "Normal,Multiply,Screen,Additive");
    addTagProp("Glow", "Float", "float", "");
    addTagProp("Tag", "String", "string", "");

    if (out.tagName == "Grid") {
        addTagProp("RowSpacing", "Float", "float", "");
        addTagProp("ColumnSpacing", "Float", "float", "");
        addTagProp("ShowGridLines", "Bool", "bool", "");
    } else if (out.tagName == "WrapPanel") {
        addTagProp("Orientation", "Enum", "Orientation", "Horizontal,Vertical");
        addTagProp("Spacing", "Float", "float", "");
        addTagProp("ItemWidth", "Float", "float", "");
        addTagProp("ItemHeight", "Float", "float", "");
    } else if (out.tagName == "DockPanel") {
        addTagProp("LastChildFill", "Bool", "bool", "");
    } else if (out.tagName == "UniformGrid") {
        addTagProp("Rows", "Int", "int", "");
        addTagProp("Columns", "Int", "int", "");
        addTagProp("FirstColumn", "Int", "int", "");
        addTagProp("Spacing", "Float", "float", "");
    } else if (out.tagName == "ScrollViewer") {
        addTagProp("VerticalScrollBarVisibility", "Enum", "ScrollBarVisibility", "Disabled,Auto,Hidden,Visible");
        addTagProp("HorizontalScrollBarVisibility", "Enum", "ScrollBarVisibility", "Disabled,Auto,Hidden,Visible");
        addTagProp("CanContentScroll", "Bool", "bool", "");
    } else if (out.tagName == "Viewbox") {
        addTagProp("Stretch", "Enum", "Stretch", "None,Fill,Uniform,UniformToFill");
        addTagProp("StretchDirection", "Enum", "StretchDirection", "UpOnly,DownOnly,Both");
    } else if (out.tagName == "Image") {
        addTagProp("Source", "String", "string", "");
        addTagProp("Stretch", "Enum", "Stretch", "None,Fill,Uniform,UniformToFill");
        addTagProp("StretchDirection", "Enum", "StretchDirection", "UpOnly,DownOnly,Both");
    } else if (out.tagName == "TextBlock") {
        addTagProp("FontFamily", "String", "string", "");
        addTagProp("LineHeight", "Float", "float", "");
        addTagProp("CharacterSpacing", "Float", "float", "");
        addTagProp("MaxLines", "Int", "int", "");
        addTagProp("TextTrimming", "Enum", "TextTrimming", "None,CharacterEllipsis,WordEllipsis");
    } else if (out.tagName == "TextBox" || out.tagName == "PasswordBox") {
        addTagProp("FontFamily", "String", "string", "");
        addTagProp("PlaceholderText", "String", "string", "");
        addTagProp("MaxLength", "Int", "int", "");
        if (out.tagName == "TextBox") {
            addTagProp("AcceptsReturn", "Bool", "bool", "");
            addTagProp("IsReadOnly", "Bool", "bool", "");
        } else {
            addTagProp("PasswordChar", "String", "string", "");
        }
    } else if (out.tagName == "Path" || out.tagName == "Rectangle" || out.tagName == "Ellipse" ||
               out.tagName == "Line" || out.tagName == "Polygon" || out.tagName == "Polyline") {
        addTagProp("Stretch", "Enum", "Stretch", "None,Fill,Uniform,UniformToFill");
        addTagProp("StrokeDashArray", "String", "string", "");
        addTagProp("StrokeStartLineCap", "Enum", "PenLineCap", "Flat,Round,Square,Triangle");
        addTagProp("StrokeEndLineCap", "Enum", "PenLineCap", "Flat,Round,Square,Triangle");
        addTagProp("TrimStart", "Float", "float", "");
        addTagProp("TrimEnd", "Float", "float", "");
        if (out.tagName == "Rectangle") {
            addTagProp("RadiusX", "Float", "float", "");
            addTagProp("RadiusY", "Float", "float", "");
        } else if (out.tagName == "Line") {
            addTagProp("X1", "Float", "float", "");
            addTagProp("Y1", "Float", "float", "");
            addTagProp("X2", "Float", "float", "");
            addTagProp("Y2", "Float", "float", "");
        } else if (out.tagName == "Polygon" || out.tagName == "Polyline") {
            addTagProp("Points", "String", "string", "");
        }
    } else if (out.tagName == "BoxShadow") {
        addTagProp("Color", "Brush", "Brush", "");
        addTagProp("BlurRadius", "Float", "float", "");
        addTagProp("OffsetX", "Float", "float", "");
        addTagProp("OffsetY", "Float", "float", "");
        addTagProp("Spread", "Float", "float", "");
        addTagProp("ShadowOpacity", "Float", "float", "");
        addTagProp("Inside", "Bool", "bool", "");
    }
    if (aero::IsXamlItemsControlType(out.tagName)) {
        addTagProp("ItemsSource", "String", "string", "");
        addTagProp("DisplayMemberPath", "String", "string", "");
    }
    if (aero::IsXamlSelectorType(out.tagName)) {
        addTagProp("SelectedIndex", "Int", "int", "");
        addTagProp("SelectedItem", "String", "string", "");
        addTagProp("SelectedValuePath", "String", "string", "");
    }
    if (out.tagName == "MotionView") {
        addTagProp("Source", "String", "string", "");
        addTagProp("Artboard", "String", "string", "");
        addTagProp("StateMachine", "String", "string", "");
        addTagProp("Stretch", "Enum", "Stretch", "None,Fill,Uniform,UniformToFill");
        addTagProp("StretchDirection", "Enum", "StretchDirection", "UpOnly,DownOnly,Both");
        addTagProp("IsPaused", "Bool", "bool", "");
        addTagProp("Speed", "Float", "float", "");
        eventSet.insert("MotionEvent");
    }

    out.properties.reserve(propMap.size());
    for (auto& [k, v] : propMap) {
        (void)k;
        out.properties.push_back(std::move(v));
    }
    std::sort(out.properties.begin(), out.properties.end(), [](const XamlReflectedProperty& a, const XamlReflectedProperty& b) {
        return a.name < b.name;
    });

    out.events.assign(eventSet.begin(), eventSet.end());
    std::sort(out.events.begin(), out.events.end());
    return out;
}

std::vector<XamlCompletionItem> XamlLanguageService::CompleteXamlAt(
    std::string_view xamlText,
    std::size_t line0Based,
    std::size_t col0Based,
    const std::vector<std::string>& resourceKeys,
    const std::vector<std::string>& bindingPaths) const {
    aero::ScopedXamlSemanticSchema guard(&schema_);
    std::vector<XamlCompletionItem> items;
    const std::size_t offset = std::min(LineCol0ToByteOffset(xamlText, line0Based, col0Based), xamlText.size());

    // Collect local x:Key resources from the document if parseable
    std::vector<std::string> mergedResKeys = resourceKeys;
    aero::XamlDomDocument parsedDom;
    const bool domOk = aero::XamlDomDocument::Parse(xamlText, parsedDom, nullptr);
    if (domOk) {
        for (const auto& el : parsedDom.Elements()) {
            if (const auto k = parsedDom.GetAttributeValue(el.id, "x:Key")) {
                if (!k->empty() && std::find(mergedResKeys.begin(), mergedResKeys.end(), std::string(*k)) == mergedResKeys.end()) {
                    mergedResKeys.emplace_back(*k);
                }
            }
        }
    }

    auto addItem = [&](std::string label, std::string insertText, std::string detail, std::string kind, std::string_view filter) {
        if (!filter.empty() && !StartsWithIgnoreCase(label, filter) && !ContainsIgnoreCase(label, filter)) {
            return;
        }
        for (const auto& existing : items) {
            if (existing.label == label) return;
        }
        items.push_back(XamlCompletionItem{std::move(label), std::move(insertText), std::move(detail), std::move(kind)});
    };

    // Scan backward from offset to identify lexical state
    bool inQuotes = false;
    char quoteChar = '"';
    std::size_t quoteOpenPos = std::string_view::npos;
    std::size_t lastOpenAngle = std::string_view::npos;

    // Look back up to 2048 bytes or start of file
    const std::size_t scanStart = offset > 2048u ? (offset - 2048u) : 0u;
    for (std::size_t i = scanStart; i < offset; ++i) {
        const char c = xamlText[i];
        if (!inQuotes) {
            if (c == '"' || c == '\'') {
                inQuotes = true;
                quoteChar = c;
                quoteOpenPos = i;
            } else if (c == '<') {
                lastOpenAngle = i;
            } else if (c == '>') {
                lastOpenAngle = std::string_view::npos;
            }
        } else if (c == quoteChar) {
            inQuotes = false;
            quoteOpenPos = std::string_view::npos;
        }
    }

    auto extractOpenTagName = [&](std::size_t ltPos) -> std::string {
        if (ltPos == std::string_view::npos || ltPos + 1u >= xamlText.size()) return {};
        std::size_t p = ltPos + 1u;
        if (xamlText[p] == '/' || xamlText[p] == '!' || xamlText[p] == '?') return {};
        std::size_t e = p;
        while (e < offset && !std::isspace(static_cast<unsigned char>(xamlText[e])) &&
               xamlText[e] != '>' && xamlText[e] != '/') {
            ++e;
        }
        return std::string(xamlText.substr(p, e - p));
    };

    // Case 1: Inside attribute value quotes `Attr="...cursor..."`
    if (inQuotes && quoteOpenPos != std::string_view::npos && lastOpenAngle != std::string_view::npos) {
        const std::string tagName = StripPrefixSv(extractOpenTagName(lastOpenAngle));
        // Find attribute name before `="`
        std::size_t eqPos = quoteOpenPos;
        while (eqPos > lastOpenAngle && xamlText[eqPos] != '=') --eqPos;
        std::string attrRawName;
        if (eqPos > lastOpenAngle && xamlText[eqPos] == '=') {
            std::size_t nameEnd = eqPos;
            while (nameEnd > lastOpenAngle && std::isspace(static_cast<unsigned char>(xamlText[nameEnd - 1u]))) --nameEnd;
            std::size_t nameStart = nameEnd;
            while (nameStart > lastOpenAngle &&
                   (std::isalnum(static_cast<unsigned char>(xamlText[nameStart - 1u])) ||
                    xamlText[nameStart - 1u] == ':' || xamlText[nameStart - 1u] == '.' || xamlText[nameStart - 1u] == '_')) {
                --nameStart;
            }
            attrRawName.assign(xamlText.substr(nameStart, nameEnd - nameStart));
        }

        const std::string_view valBeforeCursor = xamlText.substr(quoteOpenPos + 1u, offset - (quoteOpenPos + 1u));
        const std::size_t lastOpenBrace = valBeforeCursor.rfind('{');
        const std::size_t lastCloseBrace = valBeforeCursor.rfind('}');
        const bool insideMarkupExt =
            lastOpenBrace != std::string_view::npos &&
            (lastCloseBrace == std::string_view::npos || lastCloseBrace < lastOpenBrace);

        // Case 1A: Markup extension `{...`
        if (insideMarkupExt) {
            const std::string_view extBody = valBeforeCursor.substr(lastOpenBrace + 1u);
            const std::size_t firstSpace = extBody.find_first_of(" \t");
            if (firstSpace == std::string_view::npos) {
                const std::string_view prefix = TrimSv(extBody);
                addItem("{Binding }", "{Binding }", "MVVM Data Binding expression", "MarkupExtension", prefix);
                addItem("{DynamicResource }", "{DynamicResource }", "Dynamic theme/dictionary resource lookup", "MarkupExtension", prefix);
                addItem("{StaticResource }", "{StaticResource }", "Compile/load-time resource lookup", "MarkupExtension", prefix);
                addItem("{TemplateBinding }", "{TemplateBinding }", "ControlTemplate parent property binding", "MarkupExtension", prefix);
                addItem("{aero:Loc }", "{aero:Loc }", "Localized string table lookup", "MarkupExtension", prefix);
                addItem("{x:Null}", "{x:Null}", "Explicit null value", "MarkupExtension", prefix);
                addItem("{x:Type }", "{x:Type }", "Type reference", "MarkupExtension", prefix);
            } else {
                const std::string_view extHead = TrimSv(extBody.substr(0u, firstSpace));
                std::string_view argTail = extBody.substr(firstSpace + 1u);
                if (const std::size_t lastSep = argTail.find_last_of(", "); lastSep != std::string_view::npos) {
                    argTail = argTail.substr(lastSep + 1u);
                }
                const std::string_view filter = TrimSv(argTail);

                if (StartsWithIgnoreCase(extHead, "StaticResource") || StartsWithIgnoreCase(extHead, "DynamicResource")) {
                    for (const auto& rk : mergedResKeys) {
                        addItem(rk, rk, std::string(extHead) + " key", "Resource", filter);
                    }
                } else if (StartsWithIgnoreCase(extHead, "Binding")) {
                    for (const auto& bp : bindingPaths) {
                        addItem(bp, bp, "ViewModel property / command", "Binding", filter);
                    }
                    addItem("Mode=TwoWay", "Mode=TwoWay", "Bidirectional ViewModel binding", "Binding", filter);
                    addItem("Mode=OneWay", "Mode=OneWay", "Source-to-target binding", "Binding", filter);
                    addItem("Mode=OneTime", "Mode=OneTime", "Single initial evaluation", "Binding", filter);
                    addItem("FallbackValue=", "FallbackValue=", "Value when binding fails", "Binding", filter);
                    addItem("StringFormat=", "StringFormat=", "Display format pattern", "Binding", filter);
                    addItem("ElementName=", "ElementName=", "Bind to named sibling element", "Binding", filter);
                } else if (StartsWithIgnoreCase(extHead, "TemplateBinding")) {
                    std::string tplTarget = "Control";
                    if (domOk) {
                        const std::int32_t curEl = parsedDom.FindElementAtOffset(lastOpenAngle);
                        std::int32_t p = curEl;
                        while (p >= 0) {
                            const auto* pe = parsedDom.GetElement(p);
                            if (!pe) break;
                            if (pe->localName == "ControlTemplate") {
                                if (const auto tt = parsedDom.GetAttributeValue(p, "TargetType")) {
                                    const std::string uw = UnwrapMarkupType(*tt);
                                    if (!uw.empty()) tplTarget = uw;
                                }
                                break;
                            }
                            p = pe->parentId;
                        }
                    }
                    const auto tplSchema = InspectTypeSchema(tplTarget);
                    for (const auto& pr : tplSchema.properties) {
                        addItem(pr.name, pr.name, tplTarget + "." + pr.name + " (" + pr.kindStr + ")", "Property", filter);
                    }
                } else if (StartsWithIgnoreCase(extHead, "aero:Loc") || StartsWithIgnoreCase(extHead, "Loc")) {
                    addItem("HUD.Title", "HUD.Title", "Localization key", "Resource", filter);
                    addItem("HUD.Ready", "HUD.Ready", "Localization key", "Resource", filter);
                    addItem("Common.Confirm", "Common.Confirm", "Localization key", "Resource", filter);
                    addItem("Common.Cancel", "Common.Cancel", "Localization key", "Resource", filter);
                }
            }
            return items;
        }

        // Case 1B: Plain attribute value (Enum, Bool, Brush, Style)
        const std::string_view valFilter = TrimSv(valBeforeCursor);
        if (domOk && xaml_ops::IsDirectionalFocusProperty(attrRawName) &&
            schema_.FindProperty(tagName, attrRawName)) {
            const auto sourceId = parsedDom.FindElementAtOffset(lastOpenAngle);
            FocusIndex index(parsedDom);
            for (const auto& [name, id] : index.For(parsedDom, sourceId)) {
                if (id < 0 || id == sourceId || ExplicitlyUnfocusable(parsedDom, id)) continue;
                addItem(std::string(name), std::string(name), "Directional focus target", "Element", valFilter);
            }
            return items;
        }
        const std::string enumCsv = GetEnumOptionsCsv(tagName, attrRawName);
        if (!enumCsv.empty()) {
            std::size_t s = 0u;
            while (s <= enumCsv.size()) {
                const std::size_t c = enumCsv.find(',', s);
                const std::string opt = (c == std::string::npos) ? enumCsv.substr(s) : enumCsv.substr(s, c - s);
                if (!opt.empty()) {
                    addItem(opt, opt, attrRawName + " enum value", "Enum", valFilter);
                }
                if (c == std::string::npos) break;
                s = c + 1u;
            }
        } else if (aero::IsXamlBoolPropertyFor(tagName, attrRawName)) {
            addItem("True", "True", "Boolean true", "Enum", valFilter);
            addItem("False", "False", "Boolean false", "Enum", valFilter);
        } else if (aero::IsXamlBrushPropertyFor(tagName, attrRawName)) {
            addItem("Transparent", "Transparent", "Transparent brush", "Enum", valFilter);
            addItem("#FF2563EB", "#FF2563EB", "Accent Blue", "Enum", valFilter);
            addItem("#FF06B6D4", "#FF06B6D4", "HUD Cyan", "Enum", valFilter);
            addItem("#FF1E293B", "#FF1E293B", "Slate Card Surface", "Enum", valFilter);
            addItem("#FF22C55E", "#FF22C55E", "Success Green", "Enum", valFilter);
            addItem("#FFEF4444", "#FFEF4444", "Danger Red", "Enum", valFilter);
            for (const auto& rk : mergedResKeys) {
                addItem("{DynamicResource " + rk + "}", "{DynamicResource " + rk + "}", "Brush resource", "Resource", valFilter);
            }
        } else if (attrRawName == "Style") {
            for (const auto& rk : mergedResKeys) {
                addItem("{StaticResource " + rk + "}", "{StaticResource " + rk + "}", "Style resource", "Resource", valFilter);
            }
        }

        if (valFilter.empty()) {
            addItem("{Binding }", "{Binding }", "Markup Extension", "MarkupExtension", {});
            addItem("{DynamicResource }", "{DynamicResource }", "Markup Extension", "MarkupExtension", {});
            addItem("{StaticResource }", "{StaticResource }", "Markup Extension", "MarkupExtension", {});
        }
        return items;
    }

    // Case 2: Inside `<...` tag header (either Tag Name or Attribute Name)
    if (lastOpenAngle != std::string_view::npos) {
        const std::string_view sinceLt = xamlText.substr(lastOpenAngle + 1u, offset - (lastOpenAngle + 1u));
        if (!sinceLt.empty() && (sinceLt.front() == '!' || sinceLt.front() == '?' || sinceLt.front() == '/')) {
            return items;
        }
        const bool hasWhitespace = sinceLt.find_first_of(" \t\r\n") != std::string_view::npos;
        if (!hasWhitespace) {
            // Tag completion `<Prefix` or `<Tag.PropElem`
            if (const std::size_t dot = sinceLt.find('.'); dot != std::string_view::npos) {
                const std::string ownerTag(sinceLt.substr(0u, dot));
                const std::string_view propFilter = sinceLt.substr(dot + 1u);
                addItem(ownerTag + ".Resources", ownerTag + ".Resources", "Scoped ResourceDictionary", "Property", sinceLt);
                addItem(ownerTag + ".Triggers", ownerTag + ".Triggers", "Triggers collection", "Property", sinceLt);
                addItem(ownerTag + ".Style", ownerTag + ".Style", "Inline Style element", "Property", sinceLt);
                addItem(ownerTag + ".RenderTransform", ownerTag + ".RenderTransform", "2D Transform element", "Property", sinceLt);
                if (ownerTag == "Grid") {
                    addItem("Grid.RowDefinitions", "Grid.RowDefinitions", "Grid row tracks", "Property", sinceLt);
                    addItem("Grid.ColumnDefinitions", "Grid.ColumnDefinitions", "Grid column tracks", "Property", sinceLt);
                }
                const auto reflected = InspectTypeSchema(ownerTag);
                for (const auto& rp : reflected.properties) {
                    if (rp.kindStr == "Brush" || rp.kindStr == "Object") {
                        if (propFilter.empty() || StartsWithIgnoreCase(rp.name, propFilter)) {
                            addItem(ownerTag + "." + rp.name, ownerTag + "." + rp.name, "Property element (" + rp.kindStr + ")", "Property", {});
                        }
                    }
                }
                addItem("VisualStateManager.VisualStateGroups", "VisualStateManager.VisualStateGroups", "VSM State Groups", "Tag", sinceLt);
                return items;
            }

            addItem("VisualStateManager.VisualStateGroups", "VisualStateManager.VisualStateGroups", "VSM State Groups", "Tag", sinceLt);
            for (const auto& tag : knownTagNames_) {
                std::string detail = "XAML Element";
                if (const auto* ti = schema_.FindType(tag); ti != nullptr && !ti->moduleName.empty()) {
                    detail = ti->moduleName + "." + tag;
                }
                addItem(tag, tag, std::move(detail), "Tag", sinceLt);
            }
            return items;
        }

        // Attribute / Attached Setter / Event completion inside `<TagName ... cursor`
        const std::string rawTag = extractOpenTagName(lastOpenAngle);
        const std::string localTag = StripPrefixSv(rawTag);

        std::size_t tokStart = offset;
        while (tokStart > lastOpenAngle &&
               (std::isalnum(static_cast<unsigned char>(xamlText[tokStart - 1u])) ||
                xamlText[tokStart - 1u] == ':' || xamlText[tokStart - 1u] == '.' || xamlText[tokStart - 1u] == '_')) {
            --tokStart;
        }
        const std::string_view attrFilter = xamlText.substr(tokStart, offset - tokStart);

        addItem("x:Name", "x:Name=\"\"", "Element identifier", "Property", attrFilter);
        addItem("x:Key", "x:Key=\"\"", "Resource dictionary key", "Property", attrFilter);
        addItem("d:Text", "d:Text=\"\"", "Design-time sample text", "Property", attrFilter);
        addItem("d:Value", "d:Value=\"\"", "Design-time sample numeric value", "Property", attrFilter);
        addItem("d:DesignWidth", "d:DesignWidth=\"1280\"", "Artboard design width", "Property", attrFilter);
        addItem("d:DesignHeight", "d:DesignHeight=\"720\"", "Artboard design height", "Property", attrFilter);

        const auto schemaInfo = InspectTypeSchema(localTag);
        for (const auto& prop : schemaInfo.properties) {
            addItem(prop.name, prop.name + "=\"\"", prop.kindStr + " property on " + localTag, "Property", attrFilter);
        }

        static constexpr const char* kAttachedProps[][2] = {
            {"Grid.Row", "Grid row index (int)"},
            {"Grid.Column", "Grid column index (int)"},
            {"Grid.RowSpan", "Grid row span (int)"},
            {"Grid.ColumnSpan", "Grid column span (int)"},
            {"Canvas.Left", "Canvas X offset (float)"},
            {"Canvas.Top", "Canvas Y offset (float)"},
            {"Canvas.Right", "Canvas right offset (float)"},
            {"Canvas.Bottom", "Canvas bottom offset (float)"},
            {"DockPanel.Dock", "Dock edge (Left, Top, Right, Bottom)"},
            {"Panel.ZIndex", "Draw order Z-index (int)"},
        };
        for (const auto& ap : kAttachedProps) {
            addItem(ap[0], std::string(ap[0]) + "=\"\"", ap[1], "AttachedProperty", attrFilter);
        }

        for (const auto& ev : schemaInfo.events) {
            addItem(ev, ev + "=\"\"", "Routed event on " + localTag, "Event", attrFilter);
        }
        return items;
    }

    // Outside `<...`: suggest common XAML child snippets starting with `<`
    addItem("<Border />", "<Border Background=\"#FF1E293B\" CornerRadius=\"6\" Padding=\"12\"/>", "Container Border", "Tag", {});
    addItem("<StackPanel>", "<StackPanel Orientation=\"Vertical\" Spacing=\"8\">\n</StackPanel>", "Flow StackPanel", "Tag", {});
    addItem("<Grid>", "<Grid>\n</Grid>", "Layout Grid", "Tag", {});
    addItem("<TextBlock />", "<TextBlock Text=\"Label\" FontSize=\"14\"/>", "Text label", "Tag", {});
    addItem("<Button />", "<Button Content=\"Action\" Width=\"120\" Height=\"32\"/>", "Interactive Button", "Tag", {});
    return items;
}

std::vector<XamlDiagnostic> XamlLanguageService::ValidateXaml(
    std::string_view xamlText,
    const std::vector<std::string>& knownResourceKeys) const {
    aero::ScopedXamlSemanticSchema guard(&schema_);
    std::vector<XamlDiagnostic> diags;

    aero::XamlDomDocument dom;
    std::string parseErr;
    if (!aero::XamlDomDocument::Parse(xamlText, dom, &parseErr)) {
        XamlDiagnostic d;
        d.severity = XamlDiagnosticSeverity::Error;
        d.code = "XAML001";
        d.message = parseErr.empty() ? "Malformed XML/XAML document" : parseErr;
        // XamlDomDocument formats errors as "Line <ln>:<cl>: <msg>"
        if (StartsWithIgnoreCase(parseErr, "Line ")) {
            const std::size_t colon1 = parseErr.find(':', 5u);
            const std::size_t colon2 = (colon1 != std::string::npos) ? parseErr.find(':', colon1 + 1u) : std::string::npos;
            if (colon1 != std::string::npos && colon2 != std::string::npos) {
                d.line1Based = std::max(1, std::atoi(parseErr.substr(5u, colon1 - 5u).c_str()));
                d.col1Based = std::max(1, std::atoi(parseErr.substr(colon1 + 1u, colon2 - colon1 - 1u).c_str()));
                d.message = std::string(TrimSv(std::string_view(parseErr).substr(colon2 + 1u)));
            }
        }
        d.length = 8;
        diags.push_back(std::move(d));
        return diags;
    }

    std::optional<FocusIndex> focusIndex;
    std::unordered_set<std::string> validResKeys(knownResourceKeys.begin(), knownResourceKeys.end());
    for (const auto& el : dom.Elements()) {
        if (const auto k = dom.GetAttributeValue(el.id, "x:Key")) {
            if (!k->empty()) validResKeys.emplace(*k);
        }
        if (const auto n = dom.GetAttributeValue(el.id, "x:Name")) {
            if (!n->empty()) validResKeys.emplace(*n);
        }
    }

    for (const auto& el : dom.Elements()) {
        const std::string_view localOrRaw = el.localName.empty() ? std::string_view(el.rawName) : std::string_view(el.localName);

        // Property element syntax `<Owner.Property>`
        if (const std::size_t dot = localOrRaw.find('.'); dot != std::string_view::npos) {
            const std::string_view ownerPart = localOrRaw.substr(0u, dot);
            const std::string_view propPart = localOrRaw.substr(dot + 1u);
            const bool knownOwner =
                ownerPart == "VisualStateManager" ||
                schema_.FindType(ownerPart) != nullptr ||
                aero::IsXamlKnownUIElementType(ownerPart) ||
                aero::IsXamlNonUIElementType(ownerPart) ||
                IsStructuralXamlTag(ownerPart);
            if (!knownOwner || propPart.empty()) {
                XamlDiagnostic d;
                d.line1Based = el.openTagSpan.startLine;
                d.col1Based = el.openTagSpan.startColumn + 1;
                d.length = std::max(1, static_cast<int>(el.rawName.size()));
                d.severity = XamlDiagnosticSeverity::Warning;
                d.code = "XAML002";
                d.message = "Unknown property element '<" + el.rawName + ">'";
                diags.push_back(std::move(d));
            }
            continue;
        }

        // Skip x: / sys: primitive elements
        if (el.prefix == "x" || el.prefix == "sys" || el.prefix == "d" || el.prefix == "mc") {
            continue;
        }

        const bool knownTag =
            schema_.FindType(localOrRaw) != nullptr ||
            discoveredTypes_.count(std::string(localOrRaw)) > 0u ||
            aero::IsXamlKnownUIElementType(localOrRaw) ||
            aero::IsXamlNonUIElementType(localOrRaw) ||
            IsStructuralXamlTag(localOrRaw);

        if (!knownTag) {
            XamlDiagnostic d;
            d.line1Based = el.openTagSpan.startLine;
            d.col1Based = el.openTagSpan.startColumn + 1;
            d.length = std::max(1, static_cast<int>(el.rawName.size()));
            d.severity = XamlDiagnosticSeverity::Error;
            d.code = "XAML003";
            d.message = "Unknown XAML element tag '<" + el.rawName + ">'";
            diags.push_back(std::move(d));
        }

        for (const auto& attr : el.attributes) {
            if (attr.rawName == "xmlns" || attr.prefix == "xmlns" ||
                attr.prefix == "x" || attr.prefix == "d" || attr.prefix == "mc") {
                // Still check StaticResource inside d: if any, otherwise skip attribute schema check
            } else if (const std::size_t dot = attr.localName.find('.'); dot != std::string::npos) {
                const std::string_view owner = std::string_view(attr.localName).substr(0u, dot);
                const std::string_view prop = std::string_view(attr.localName).substr(dot + 1u);
                const bool okAttached =
                    IsKnownAttachedProperty(owner, prop) ||
                    schema_.FindAttachedSetter(owner, prop) != nullptr ||
                    schema_.FindProperty(owner, prop) != nullptr;
                if (!okAttached) {
                    XamlDiagnostic d;
                    d.line1Based = attr.nameSpan.startLine;
                    d.col1Based = attr.nameSpan.startColumn;
                    d.length = std::max(1, static_cast<int>(attr.rawName.size()));
                    d.severity = XamlDiagnosticSeverity::Warning;
                    d.code = "XAML004";
                    d.message = "Unknown attached property '" + attr.rawName + "'";
                    diags.push_back(std::move(d));
                }
            } else if (knownTag) {
                const bool okAttr =
                    schema_.FindProperty(localOrRaw, attr.localName) != nullptr ||
                    schema_.HasEvent(localOrRaw, attr.localName) ||
                    aero::IsXamlDirectUIPropertyFor(localOrRaw, attr.localName) ||
                    aero::IsXamlEventAttributeFor(localOrRaw, attr.localName) ||
                    IsValidSpecialAttributeOnTag(localOrRaw, attr.localName);
                if (!okAttr) {
                    XamlDiagnostic d;
                    d.line1Based = attr.nameSpan.startLine;
                    d.col1Based = attr.nameSpan.startColumn;
                    d.length = std::max(1, static_cast<int>(attr.rawName.size()));
                    d.severity = XamlDiagnosticSeverity::Warning;
                    d.code = "XAML005";
                    d.message = "Unknown property or event '" + attr.rawName + "' on '<" + std::string(localOrRaw) + ">'";
                    diags.push_back(std::move(d));
                }
            }

            const auto targetName = TrimSv(attr.value);
            if (xaml_ops::IsDirectionalFocusProperty(attr.rawName) && !targetName.empty() &&
                targetName.front() != '{' && schema_.FindProperty(localOrRaw, attr.rawName)) {
                if (!focusIndex) focusIndex.emplace(dom);
                const auto& targets = focusIndex->For(dom, el.id);
                const auto it = targets.find(targetName);
                const bool missing = it == targets.end();
                const bool ambiguous = !missing && it->second < 0;
                if (missing || ambiguous || ExplicitlyUnfocusable(dom, it->second)) {
                    XamlDiagnostic d;
                    d.line1Based = attr.valueInnerSpan.startLine;
                    d.col1Based = attr.valueInnerSpan.startColumn;
                    d.length = std::max(1, static_cast<int>(attr.rawValueLiteral.size()));
                    d.severity = XamlDiagnosticSeverity::Warning;
                    d.code = missing || ambiguous ? "XAML007" : "XAML008";
                    d.message = attr.rawName + " target '" + std::string(targetName) + "'" +
                        (missing ? " was not found in this namescope" :
                         ambiguous ? " is ambiguous in this namescope" :
                         " is explicitly non-focusable, disabled or hidden");
                    diags.push_back(std::move(d));
                }
            }

            // Check unresolved `{StaticResource Key}`
            bool isStatic = false;
            std::string refKey;
            if (ExtractResourceMarkupKey(attr.value, isStatic, refKey) && isStatic) {
                if (validResKeys.count(refKey) == 0u) {
                    XamlDiagnostic d;
                    d.line1Based = attr.valueInnerSpan.startLine;
                    d.col1Based = attr.valueInnerSpan.startColumn;
                    d.length = std::max(1, static_cast<int>(attr.rawValueLiteral.size()));
                    d.severity = XamlDiagnosticSeverity::Warning;
                    d.code = "XAML006";
                    d.message = "Unresolved StaticResource key '" + refKey + "'";
                    diags.push_back(std::move(d));
                }
            }
        }
    }

    return diags;
}

std::optional<XamlHoverResult> XamlLanguageService::HoverXamlAt(
    std::string_view xamlText,
    std::size_t line0Based,
    std::size_t col0Based) const {
    XamlResourceGraphIndex emptyIndex;
    return HoverXamlAt(xamlText, line0Based, col0Based, emptyIndex);
}

std::optional<XamlHoverResult> XamlLanguageService::HoverXamlAt(
    std::string_view xamlText,
    std::size_t line0Based,
    std::size_t col0Based,
    const XamlResourceGraphIndex& resourceIndex) const {
    aero::ScopedXamlSemanticSchema guard(&schema_);
    aero::XamlDomDocument dom;
    if (!aero::XamlDomDocument::Parse(xamlText, dom, nullptr)) {
        return std::nullopt;
    }

    const int line1 = static_cast<int>(line0Based) + 1;
    const int col1 = static_cast<int>(col0Based) + 1;
    const std::int32_t elemId = dom.FindElementAtLineCol(line1, col1);
    const auto* el = dom.GetElement(elemId);
    if (!el) return std::nullopt;

    const std::string localTag = el->localName.empty() ? el->rawName : el->localName;

    // 1. Check if cursor is on an attribute of `el`
    for (const auto& attr : el->attributes) {
        if (!attr.fullSpan.ContainsLineCol(line1, col1)) continue;

        // Check resource reference hover inside value
        bool isStatic = false;
        std::string resKey;
        if (attr.valueInnerSpan.ContainsLineCol(line1, col1) &&
            ExtractResourceMarkupKey(attr.value, isStatic, resKey)) {
            XamlHoverResult hr;
            hr.line1Based = attr.valueInnerSpan.startLine;
            hr.col1Based = attr.valueInnerSpan.startColumn;
            hr.title = (isStatic ? "StaticResource " : "DynamicResource ") + resKey;

            if (const auto* entry = resourceIndex.FindByKey(resKey)) {
                hr.detail = entry->kind + " = " + entry->previewValue + " [" + entry->scopeLabel + "]";
                hr.markdown = "**" + hr.title + "**\n" + hr.detail + "\nSource: `" + entry->relPath + ":" + std::to_string(entry->line1Based) + "`";
                return hr;
            }
            for (const auto& cand : dom.Elements()) {
                if (const auto ck = dom.GetAttributeValue(cand.id, "x:Key"); ck && *ck == resKey) {
                    std::string preview = cand.localName.empty() ? cand.rawName : cand.localName;
                    if (const auto col = dom.GetAttributeValue(cand.id, "Color")) {
                        preview += " (" + std::string(*col) + ")";
                    } else if (!TrimSv(cand.innerText).empty()) {
                        preview += " (" + std::string(TrimSv(cand.innerText)) + ")";
                    }
                    hr.detail = preview + " [Local Line " + std::to_string(cand.openTagSpan.startLine) + "]";
                    hr.markdown = "**" + hr.title + "**\n" + hr.detail;
                    return hr;
                }
            }
            hr.detail = "Theme / Runtime Resource Key";
            hr.markdown = "**" + hr.title + "**\n" + hr.detail;
            return hr;
        }

        // Attribute property / event hover
        XamlHoverResult hr;
        hr.line1Based = attr.nameSpan.startLine;
        hr.col1Based = attr.nameSpan.startColumn;

        if (aero::IsXamlEventAttributeFor(localTag, attr.localName) || schema_.HasEvent(localTag, attr.localName)) {
            hr.title = localTag + "." + attr.rawName + " (RoutedEvent)";
            hr.detail = "Handler: " + (attr.value.empty() ? std::string("<none>") : attr.value);
            hr.markdown = "**" + hr.title + "**\nSignature: `public void Handler(object sender, RoutedEventArgs e)`";
            return hr;
        }

        aero::XamlSemanticPropKind kind = InferFallbackPropKind(localTag, attr.localName);
        std::string typeName = PropKindToString(kind);
        if (const auto* pi = schema_.FindProperty(localTag, attr.localName)) {
            if (pi->kind != aero::XamlSemanticPropKind::Unknown) kind = pi->kind;
            if (!pi->typeName.empty()) typeName = pi->typeName;
        }
        const int defBindMode = aero::ResolveDefaultBindingMode(localTag, attr.localName);
        const std::string modeStr = (defBindMode == 1) ? "TwoWay" : "OneWay";
        hr.title = localTag + "." + attr.rawName + " : " + typeName;
        hr.detail = std::string("Kind: ") + PropKindToString(kind) + " | DefaultBinding: " + modeStr;
        const std::string enumCsv = GetEnumOptionsCsv(localTag, attr.rawName);
        if (!enumCsv.empty()) {
            hr.detail += " | Values: " + enumCsv;
        }
        hr.markdown = "**" + hr.title + "**\n" + hr.detail;
        return hr;
    }

    // 2. Cursor is on `<TagName>` or `</TagName>`
    if (el->openTagSpan.ContainsLineCol(line1, col1) || el->closeTagSpan.ContainsLineCol(line1, col1)) {
        const auto info = InspectTypeSchema(localTag);
        XamlHoverResult hr;
        hr.line1Based = el->openTagSpan.startLine;
        hr.col1Based = el->openTagSpan.startColumn;
        hr.title = "<" + el->rawName + ">";
        hr.detail = info.baseChain;
        if (!info.contentProperty.empty()) {
            hr.detail += "  [ContentProperty(\"" + info.contentProperty + "\")]";
        }
        hr.markdown = "**" + hr.title + "**\nInheritance: `" + info.baseChain + "`";
        if (!info.contentProperty.empty()) {
            hr.markdown += "\nContentProperty: `" + info.contentProperty + "`";
        }
        return hr;
    }

    return std::nullopt;
}

std::optional<XamlDefinitionLocation> XamlLanguageService::LocateDefinition(
    std::string_view xamlText,
    std::size_t line0Based,
    std::size_t col0Based,
    const XamlResourceGraphIndex& resourceIndex,
    const std::vector<XamlScriptSourceRef>& projectScripts,
    std::string_view currentXamlPath) const {
    return LocateDefinition(xamlText, line0Based, col0Based, resourceIndex.Entries(), projectScripts, currentXamlPath);
}

std::optional<XamlDefinitionLocation> XamlLanguageService::LocateDefinition(
    std::string_view xamlText,
    std::size_t line0Based,
    std::size_t col0Based,
    const XamlResourceGraphIndex& resourceIndex,
    const std::unordered_map<std::string, std::string>& scriptBuffersByPath,
    std::string_view currentXamlPath) const {
    std::vector<XamlScriptSourceRef> scripts;
    scripts.reserve(scriptBuffersByPath.size());
    for (const auto& [path, content] : scriptBuffersByPath) {
        scripts.push_back(XamlScriptSourceRef{path, content});
    }
    return LocateDefinition(xamlText, line0Based, col0Based, resourceIndex.Entries(), scripts, currentXamlPath);
}

std::optional<XamlDefinitionLocation> XamlLanguageService::LocateDefinition(
    std::string_view xamlText,
    std::size_t line0Based,
    std::size_t col0Based,
    const std::vector<XamlResourceEntry>& resourceEntries,
    const std::vector<XamlScriptSourceRef>& projectScripts,
    std::string_view currentXamlPath) const {
    aero::ScopedXamlSemanticSchema guard(&schema_);
    aero::XamlDomDocument dom;
    if (!aero::XamlDomDocument::Parse(xamlText, dom, nullptr)) {
        return std::nullopt;
    }

    const int line1 = static_cast<int>(line0Based) + 1;
    const int col1 = static_cast<int>(col0Based) + 1;
    const std::int32_t elemId = dom.FindElementAtLineCol(line1, col1);
    const auto* el = dom.GetElement(elemId);
    if (!el) return std::nullopt;

    // Extract root x:Class short name if present to prioritize code-behind file
    std::string rootClassShort;
    if (dom.RootElementId() >= 0) {
        if (const auto xCls = dom.GetAttributeValue(dom.RootElementId(), "x:Class")) {
            rootClassShort = StripPrefixSv(*xCls);
        }
    }

    auto findClassInScripts = [&](std::string_view classShortName) -> std::optional<XamlDefinitionLocation> {
        if (classShortName.empty()) return std::nullopt;
        const std::string needle = "class " + std::string(classShortName);
        for (const auto& sc : projectScripts) {
            std::istringstream iss(sc.content);
            std::string line;
            int ln = 0;
            while (std::getline(iss, line)) {
                ++ln;
                std::string_view t = TrimSv(line);
                if (StartsWithIgnoreCase(t, "//")) continue;
                const std::size_t pos = line.find(needle);
                if (pos != std::string::npos) {
                    const std::size_t after = pos + needle.size();
                    if (after == line.size() || (!std::isalnum(static_cast<unsigned char>(line[after])) && line[after] != '_')) {
                        return XamlDefinitionLocation{sc.filePath, ln, static_cast<int>(pos) + 1, std::string(classShortName)};
                    }
                }
            }
        }
        return std::nullopt;
    };

    auto findMethodInScripts = [&](std::string_view methodName) -> std::optional<XamlDefinitionLocation> {
        if (methodName.empty()) return std::nullopt;
        // Sort scripts so the file containing rootClassShort is searched first
        std::vector<const XamlScriptSourceRef*> ordered;
        ordered.reserve(projectScripts.size());
        for (const auto& sc : projectScripts) {
            if (!rootClassShort.empty() && sc.content.find("class " + rootClassShort) != std::string::npos) {
                ordered.insert(ordered.begin(), &sc);
            } else {
                ordered.push_back(&sc);
            }
        }
        const std::string pat = "void " + std::string(methodName);
        for (const auto* sc : ordered) {
            std::istringstream iss(sc->content);
            std::string line;
            int ln = 0;
            while (std::getline(iss, line)) {
                ++ln;
                std::string_view t = TrimSv(line);
                if (StartsWithIgnoreCase(t, "//")) continue;
                const std::size_t p = line.find(pat);
                if (p != std::string::npos) {
                    std::size_t after = p + pat.size();
                    while (after < line.size() && std::isspace(static_cast<unsigned char>(line[after]))) ++after;
                    if (after < line.size() && line[after] == '(') {
                        return XamlDefinitionLocation{sc->filePath, ln, static_cast<int>(p) + 1, std::string(methodName)};
                    }
                }
            }
        }
        return std::nullopt;
    };

    const std::string localTag = el->localName.empty() ? el->rawName : el->localName;

    for (const auto& attr : el->attributes) {
        if (!attr.fullSpan.ContainsLineCol(line1, col1)) continue;

        // 1. x:Class="Namespace.ClassName"
        if (attr.rawName == "x:Class" || attr.localName == "Class") {
            return findClassInScripts(StripPrefixSv(attr.value));
        }

        // 2. {StaticResource Key} / {DynamicResource Key}
        bool isStatic = false;
        std::string resKey;
        if (ExtractResourceMarkupKey(attr.value, isStatic, resKey)) {
            for (const auto& entry : resourceEntries) {
                if (entry.key == resKey) {
                    const std::string& pathOut = !entry.absPath.empty() ? entry.absPath : entry.relPath;
                    return XamlDefinitionLocation{pathOut, entry.line1Based, 1, resKey};
                }
            }
            // Local <Resources> fallback inside current XAML document
            for (const auto& cand : dom.Elements()) {
                if (const auto ck = dom.GetAttributeValue(cand.id, "x:Key"); ck && *ck == resKey) {
                    return XamlDefinitionLocation{
                        std::string(currentXamlPath),
                        cand.openTagSpan.startLine,
                        cand.openTagSpan.startColumn,
                        resKey};
                }
            }
            return std::nullopt;
        }

        if (xaml_ops::IsDirectionalFocusProperty(attr.rawName) && schema_.FindProperty(localTag, attr.rawName)) {
            FocusIndex index(dom);
            const auto& targets = index.For(dom, elemId);
            const auto it = targets.find(TrimSv(attr.value));
            if (it == targets.end() || it->second < 0) return std::nullopt;
            const auto* name = dom.FindAttribute(it->second, "x:Name");
            if (!name) name = dom.FindAttribute(it->second, "Name");
            if (!name) return std::nullopt;
            return XamlDefinitionLocation{std::string(currentXamlPath), name->valueInnerSpan.startLine,
                name->valueInnerSpan.startColumn, name->value};
        }

        // 3. Routed event handler e.g. Click="OnBoostClicked"
        if (aero::IsXamlEventAttributeFor(localTag, attr.localName) || schema_.HasEvent(localTag, attr.localName)) {
            const std::string_view handler = TrimSv(attr.value);
            if (!handler.empty()) {
                return findMethodInScripts(handler);
            }
        }
    }

    // 4. Custom control tag `<MyCustomWidget ...>` -> jump to `.rs` class
    if (el->openTagSpan.ContainsLineCol(line1, col1) || el->closeTagSpan.ContainsLineCol(line1, col1)) {
        return findClassInScripts(localTag);
    }

    return std::nullopt;
}

std::string XamlLanguageService::FormatXamlDocument(
    std::string_view xamlText,
    int indentSpaces,
    int wrapAttrThreshold) const {
    aero::XamlDomDocument dom;
    if (!aero::XamlDomDocument::Parse(xamlText, dom, nullptr) || dom.RootElementId() < 0) {
        return std::string(xamlText);
    }

    const int step = std::max(1, indentSpaces);
    const int wrapThreshold = std::max(1, wrapAttrThreshold);
    const auto& comments = dom.Comments();
    std::size_t nextCommentIdx = 0u;

    std::string out;
    out.reserve(xamlText.size() + 256u);

    // Preserve leading XML declaration `<?xml ...?>` if present
    {
        std::string_view trimmedTop = TrimSv(xamlText);
        if (StartsWithIgnoreCase(trimmedTop, "<?xml")) {
            const std::size_t piEnd = trimmedTop.find("?>");
            if (piEnd != std::string_view::npos) {
                out.append(trimmedTop.substr(0u, piEnd + 2u));
                out.push_back('\n');
            }
        }
    }

    auto emitCommentsBefore = [&](std::size_t limitOffset, int depth) {
        while (nextCommentIdx < comments.size() &&
               comments[nextCommentIdx].span.startOffset < limitOffset) {
            out.append(static_cast<std::size_t>(depth * step), ' ');
            out += "<!--";
            out += comments[nextCommentIdx].text;
            out += "-->\n";
            ++nextCommentIdx;
        }
    };

    auto formatElement = [&](auto& self, std::int32_t elemId, int depth) -> void {
        const auto* el = dom.GetElement(elemId);
        if (!el) return;

        emitCommentsBefore(el->openTagSpan.startOffset, depth);

        const std::string indent(static_cast<std::size_t>(depth * step), ' ');
        out += indent;
        out.push_back('<');
        out += el->rawName;

        const bool wrapAttrs = static_cast<int>(el->attributes.size()) >= wrapThreshold;
        const std::string attrWrapIndent(indent.size() + 1u + el->rawName.size() + 1u, ' ');

        for (std::size_t i = 0u; i < el->attributes.size(); ++i) {
            const auto& attr = el->attributes[i];
            if (wrapAttrs && i > 0u) {
                out.push_back('\n');
                out += attrWrapIndent;
            } else {
                out.push_back(' ');
            }
            out += attr.rawName;
            out.push_back('=');
            const char q = (attr.quoteChar == '\'') ? '\'' : '"';
            out.push_back(q);
            out += aero::EncodeXmlAttributeValue(attr.value, q);
            out.push_back(q);
        }

        const std::string_view trimmedInner = TrimSv(el->innerText);
        const bool hasInteriorComments =
            !el->isSelfClosing &&
            nextCommentIdx < comments.size() &&
            comments[nextCommentIdx].span.startOffset < el->closeTagSpan.startOffset;

        if (el->children.empty() && trimmedInner.empty() && !hasInteriorComments) {
            out += "/>\n";
            return;
        }

        if (el->children.empty() && !hasInteriorComments &&
            trimmedInner.find('\n') == std::string_view::npos) {
            out.push_back('>');
            out.append(trimmedInner);
            out += "</";
            out += el->rawName;
            out += ">\n";
            return;
        }

        out += ">\n";
        for (std::int32_t childId : el->children) {
            self(self, childId, depth + 1);
        }
        if (!el->isSelfClosing) {
            emitCommentsBefore(el->closeTagSpan.startOffset, depth + 1);
        }
        if (!trimmedInner.empty()) {
            out.append(static_cast<std::size_t>((depth + 1) * step), ' ');
            out.append(trimmedInner);
            out.push_back('\n');
        }
        out += indent;
        out += "</";
        out += el->rawName;
        out += ">\n";
    };

    formatElement(formatElement, dom.RootElementId(), 0);
    emitCommentsBefore(xamlText.size() + 1u, 0);
    return out;
}

} // namespace aero_studio
