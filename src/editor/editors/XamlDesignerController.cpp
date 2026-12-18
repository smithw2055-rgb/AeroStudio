#include "aero_studio/editors/XamlDesignerController.hpp"
#include "aero_studio/lang/XamlDomEditorOps.hpp"
#include "aero/compiler/XmlPullLexer.hpp"
#include "XamlNameScope.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <unordered_map>
#include <unordered_set>

namespace aero_studio {

namespace {

[[nodiscard]] std::uint64_t PackVisualId(aero::VisualNodeId id) noexcept {
    return (static_cast<std::uint64_t>(id.generation) << 32u) |
           static_cast<std::uint64_t>(id.index);
}

[[nodiscard]] std::string ToLowerCopy(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (const char ch : sv) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

[[nodiscard]] std::string_view TrimSv(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1u);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1u);
    }
    return s;
}

[[nodiscard]] bool TryParseFloat(std::string_view sv, float& outVal) noexcept {
    const std::string trimmed(TrimSv(sv));
    if (trimmed.empty()) return false;
    char* endPtr = nullptr;
    const float v = std::strtof(trimmed.c_str(), &endPtr);
    if (endPtr == trimmed.c_str()) return false;
    outVal = v;
    return true;
}

// A gesture must not replace an expression or a property element with a literal.
[[nodiscard]] bool HasAuthoredExpression(
    const aero::XamlDomDocument& dom, std::int32_t id, std::string_view property) {
    if (const auto value = dom.GetAttributeValue(id, property); value && !TrimSv(*value).empty() &&
        TrimSv(*value).front() == '{') return true;
    const auto* node = dom.GetElement(id);
    if (!node) return false;
    const auto dotted = property.find('.') != std::string_view::npos
        ? std::string(property) : node->localName + "." + std::string(property);
    for (auto child : node->children) {
        if (const auto* ch = dom.GetElement(child); ch && ch->localName == dotted) return true;
    }
    return false;
}

struct ParsedThickness {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
};

[[nodiscard]] ParsedThickness ParseThicknessAttr(std::string_view sv) noexcept {
    ParsedThickness t{};
    const std::string_view trimmed = TrimSv(sv);
    if (trimmed.empty()) return t;

    float vals[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    int count = 0;
    std::size_t pos = 0u;
    while (pos <= trimmed.size() && count < 4) {
        std::size_t sep = trimmed.find_first_of(", ", pos);
        const std::string_view token = (sep == std::string_view::npos)
            ? trimmed.substr(pos)
            : trimmed.substr(pos, sep - pos);
        if (!token.empty()) {
            float f = 0.0f;
            if (TryParseFloat(token, f)) {
                vals[count++] = f;
            }
        }
        if (sep == std::string_view::npos) break;
        pos = sep + 1u;
    }

    if (count == 1) {
        t.left = t.top = t.right = t.bottom = vals[0];
    } else if (count == 2) {
        t.left = t.right = vals[0];
        t.top = t.bottom = vals[1];
    } else if (count >= 4) {
        t.left = vals[0];
        t.top = vals[1];
        t.right = vals[2];
        t.bottom = vals[3];
    } else if (count == 3) {
        t.left = vals[0];
        t.top = vals[1];
        t.right = vals[2];
        t.bottom = vals[1];
    }
    return t;
}

[[nodiscard]] bool ReadLayoutScalar(
    const aero::XamlDomDocument& dom, std::int32_t id, std::string_view name, float& out) {
    out = 0.0f;
    if (HasAuthoredExpression(dom, id, name)) return false;
    const auto value = dom.GetAttributeValue(id, name);
    if (!value) return true;
    const std::string text(TrimSv(*value));
    if (text.empty()) return false;
    char* end = nullptr;
    out = std::strtof(text.c_str(), &end);
    return end == text.c_str() + text.size() && std::isfinite(out);
}

[[nodiscard]] const aero::XamlDomElement* TransformGroupChildren(
    const aero::XamlDomDocument& dom, const aero::XamlDomElement* group) noexcept {
    for (auto id : group->children) {
        if (const auto* child = dom.GetElement(id); child && child->localName == "TransformGroup.Children") return child;
    }
    return group;
}

[[nodiscard]] std::string LayoutNumber(float value) {
    char buffer[64];
    const auto formatted = std::to_chars(buffer, buffer + sizeof(buffer), value);
    return formatted.ec == std::errc{} ? std::string(buffer, formatted.ptr) : std::string{};
}

[[nodiscard]] bool HasAncestorReference(const aero::XamlDomDocument& dom, const aero::XamlDomElement& root) {
    for (const auto& node : dom.Elements()) {
        if (node.fullSpan.startOffset < root.fullSpan.startOffset ||
            node.fullSpan.endOffset > root.fullSpan.endOffset) continue;
        if (node.localName == "RelativeSource") return true;
        for (const auto& attr : node.attributes) {
            if (attr.value.find("RelativeSource") != std::string::npos &&
                (attr.value.find("Ancestor") != std::string::npos ||
                 attr.value.find("PreviousData") != std::string::npos)) return true;
        }
    }
    return false;
}

using XamlNamespaceContext = std::unordered_map<std::string, std::string>;

[[nodiscard]] XamlNamespaceContext InheritedXmlNamespaces(
    const aero::XamlDomDocument& dom, std::int32_t parentId) {
    XamlNamespaceContext result;
    for (const auto* p = dom.GetElement(parentId); p; p = dom.GetElement(p->parentId)) {
        for (const auto& attr : p->attributes) {
            if (attr.rawName == "xmlns" || attr.prefix == "xmlns") result.emplace(attr.rawName, attr.value);
        }
    }
    return result; // The nearest declaration of each prefix wins.
}

[[nodiscard]] bool HasReparentContextBoundary(
    const aero::XamlDomDocument& dom, const aero::XamlDomElement& node) {
    auto declaresContext = [](std::string_view property) {
        if (const auto dot = property.rfind('.'); dot != std::string_view::npos) property.remove_prefix(dot + 1u);
        return property == "DataContext" || property == "Resources" || property == "Style" ||
            property == "Template" || property == "ItemTemplate" || property == "OverridesDefaultStyle" ||
            property == "FlowDirection" || property == "Language" ||
            property == "FontFamily" || property == "FontSize" || property == "FontWeight" ||
            property == "FontStyle" || property == "FontStretch" || property == "Foreground" ||
            property == "IsEnabled" || property == "Visibility" || property == "Opacity";
    };
    for (const auto& attr : node.attributes) {
        if (declaresContext(attr.localName) || attr.rawName == "x:Class" ||
            attr.prefix == "xml" || attr.prefix == "mc") return true;
    }
    for (auto id : node.children) {
        if (const auto* prop = dom.GetElement(id); prop && prop->localName.find('.') != std::string::npos &&
            declaresContext(prop->localName)) return true;
    }
    return false;
}

[[nodiscard]] std::string FormatCompactNumber(float value) {
    if (std::fabs(value - std::round(value)) <= 1e-3f) {
        return std::to_string(static_cast<long long>(std::llround(value)));
    }
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(value));
    std::string out(buf);
    while (out.size() > 1u && out.back() == '0') out.pop_back();
    if (!out.empty() && out.back() == '.') out.pop_back();
    return out;
}

[[nodiscard]] std::string FormatThickness(const ParsedThickness& t) {
    return FormatCompactNumber(t.left) + "," +
           FormatCompactNumber(t.top) + "," +
           FormatCompactNumber(t.right) + "," +
           FormatCompactNumber(t.bottom);
}

[[nodiscard]] std::string GetElementNameAttr(
    const aero::XamlDomDocument& dom,
    std::int32_t elementId) {
    if (const auto xn = dom.GetAttributeValue(elementId, "x:Name"); xn.has_value() && !xn->empty()) {
        return std::string(*xn);
    }
    if (const auto n = dom.GetAttributeValue(elementId, "Name"); n.has_value() && !n->empty()) {
        return std::string(*n);
    }
    return {};
}

// MarkupExtensionNode keeps values but not token spans. Walk only complete
// extensions and their argument values: never search a literal for "ElementName=".
void FindBindingNameReferences(
    std::string_view expr, std::string_view name, std::vector<std::string_view>& matches,
    unsigned depth = 0u) {
    expr = TrimSv(expr);
    if (expr.size() < 3u || expr.front() != '{' || expr[1] == '}' || expr.back() != '}' || depth >= 32u) return;
    const auto body = TrimSv(expr.substr(1u, expr.size() - 2u));
    const auto typeEnd = body.find_first_of(" \t\r\n,");
    if (typeEnd == std::string_view::npos) return;
    const bool isBinding = body.substr(0u, typeEnd) == "Binding";
    const bool isReference = body.substr(0u, typeEnd) == "x:Reference";

    // A comma in a nested extension, quoted parameter or path indexer is data.
    std::size_t start = typeEnd;
    int nesting = 0;
    char quote = 0;
    for (std::size_t i = start; i <= body.size(); ++i) {
        const char c = i < body.size() ? body[i] : ',';
        if (c == '\\') { ++i; continue; }
        if (quote != 0) {
            if (c == quote) quote = 0;
        } else if (c == '\'' || c == '"') {
            quote = c;
        } else if (c == '{' || c == '[' || c == '(') {
            ++nesting;
        } else if (c == '}' || c == ']' || c == ')') {
            if (--nesting < 0) return;
        } else if (c == ',' && nesting == 0) {
            const auto arg = TrimSv(body.substr(start, i - start));
            start = i + 1u;
            if (arg.empty()) continue;
            const auto eq = arg.front() == '{' ? std::string_view::npos : arg.find('=');
            auto value = eq == std::string_view::npos ? arg : TrimSv(arg.substr(eq + 1u));
            if (!value.empty() && value.front() == '{') {
                FindBindingNameReferences(value, name, matches, depth + 1u);
            } else if ((isBinding && eq != std::string_view::npos && TrimSv(arg.substr(0u, eq)) == "ElementName") ||
                       (isReference && (eq == std::string_view::npos || TrimSv(arg.substr(0u, eq)) == "Name"))) {
                if (value.size() >= 2u && (value.front() == '\'' || value.front() == '"') &&
                    value.back() == value.front()) {
                    value = value.substr(1u, value.size() - 2u);
                }
                if (value == name) matches.push_back(value);
            }
        }
    }
}

// Map a decoded byte offset back to the author's spelling without normalizing
// unrelated XML entities, quotes, indentation or multiline expressions.
[[nodiscard]] std::size_t RawXamlOffset(std::string_view raw, std::size_t offset) {
    for (auto i = raw.find('&'); i < offset; i = raw.find('&', i + 1u)) {
        const auto end = raw.find(';', i);
        if (end == std::string_view::npos) break;
        const auto entity = raw.substr(i, end - i + 1u);
        offset += entity.size() - aero::DecodeXmlEntities(entity).size();
        i = end;
    }
    return offset;
}

void AppendRenameReferences(
    const aero::XamlDomDocument& dom, const aero::XamlDomElement& node,
    std::string_view oldName, const std::string& newName, std::vector<aero::XamlTextPatch>& patches) {
    std::vector<std::string_view> matches;
    for (const auto& attr : node.attributes) {
        const auto value = TrimSv(attr.value);
        if (value.empty()) continue;
        matches.clear();
        if (value == oldName && (attr.rawName == "Storyboard.TargetName" || attr.rawName == "TargetName" ||
            xaml_ops::IsDirectionalFocusProperty(attr.rawName) ||
            (node.localName == "Binding" && attr.rawName == "ElementName") ||
            (node.rawName == "x:Reference" && attr.rawName == "Name"))) {
            matches.push_back(value);
        } else if (value.front() == '{' && (value.find("ElementName") != std::string_view::npos ||
                   value.find("x:Reference") != std::string_view::npos)) {
            FindBindingNameReferences(value, oldName, matches);
        }
        for (auto match : matches) {
            const auto pos = static_cast<std::size_t>(match.data() - attr.value.data());
            const auto begin = RawXamlOffset(attr.rawValueLiteral, pos);
            const auto end = RawXamlOffset(attr.rawValueLiteral, pos + match.size());
            patches.push_back({attr.valueInnerSpan.startOffset + begin, end - begin, newName});
        }
    }
    if ((node.localName == "Binding.ElementName" || node.rawName == "x:Reference") &&
        !node.isSelfClosing && node.children.empty()) {
        const auto raw = std::string_view(dom.SourceText()).substr(
            node.openTagSpan.endOffset, node.closeTagSpan.startOffset - node.openTagSpan.endOffset);
        const auto literal = TrimSv(raw);
        if (aero::DecodeXmlEntities(literal) == oldName) {
            const auto offset = static_cast<std::size_t>(literal.data() - raw.data());
            patches.push_back({node.openTagSpan.endOffset + offset, literal.size(), newName});
        }
    }
}

[[nodiscard]] bool IsNonVisualXamlTag(std::string_view tag) noexcept {
    if (tag.find('.') != std::string_view::npos) return true;
    const auto endsWith = [&](std::string_view suffix) noexcept {
        return tag.size() >= suffix.size() &&
               tag.compare(tag.size() - suffix.size(), suffix.size(), suffix) == 0;
    };
    if (endsWith("Converter") || endsWith("Transform") || endsWith("Transform3D") ||
        endsWith("Projection") || endsWith("Effect") || endsWith("Brush") ||
        endsWith("Ease") || endsWith("KeyFrame") || endsWith("Animation") ||
        endsWith("Trigger") || endsWith("Action") || endsWith("Behavior") ||
        endsWith("Geometry")) {
        return true;
    }
    return tag == "RowDefinition" || tag == "ColumnDefinition" ||
           tag == "ResourceDictionary" || tag == "Style" || tag == "Setter" ||
           tag == "Binding" || tag == "MultiBinding" || tag == "Condition" ||
           tag == "VisualStateGroup" || tag == "VisualState" || tag == "VisualTransition" ||
           tag == "Storyboard" || tag == "BeginStoryboard" || tag == "GradientStop" ||
           tag == "ControlTemplate" || tag == "DataTemplate" || tag == "ItemsPanelTemplate" ||
           tag == "Interaction";
}

[[nodiscard]] bool IsTextBearingControlTag(std::string_view tag) noexcept {
    return tag == "TextBlock" || tag == "TextBox" || tag == "Button" ||
           tag == "Label" || tag == "CheckBox" || tag == "RadioButton";
}

[[nodiscard]] bool IsSingleChildContainerTag(std::string_view tag) noexcept {
    return tag == "Border" || tag == "Button" || tag == "ScrollViewer" ||
           tag == "Viewbox" || tag == "ContentControl";
}

[[nodiscard]] bool IsMultiChildPanelTag(std::string_view tag) noexcept {
    return tag == "Grid" || tag == "StackPanel" || tag == "Canvas" ||
           tag == "WrapPanel" || tag == "DockPanel" || tag == "UniformGrid";
}

[[nodiscard]] float DefaultControlWidth(std::string_view localName) noexcept {
    if (localName == "Button") return 120.0f;
    if (localName == "TextBlock") return 140.0f;
    if (localName == "TextBox") return 180.0f;
    if (localName == "Slider" || localName == "ProgressBar") return 160.0f;
    if (localName == "CheckBox") return 120.0f;
    if (localName == "Image" || localName == "RenderTargetView") return 96.0f;
    if (localName == "Rectangle" || localName == "Ellipse") return 96.0f;
    if (localName == "Path") return 120.0f;
    if (localName == "Border") return 220.0f;
    return 260.0f;
}

[[nodiscard]] float DefaultControlHeight(std::string_view localName) noexcept {
    if (localName == "Button") return 32.0f;
    if (localName == "TextBlock") return 22.0f;
    if (localName == "TextBox") return 28.0f;
    if (localName == "Slider") return 24.0f;
    if (localName == "ProgressBar") return 16.0f;
    if (localName == "CheckBox") return 24.0f;
    if (localName == "Image" || localName == "RenderTargetView") return 96.0f;
    if (localName == "Rectangle" || localName == "Ellipse") return 64.0f;
    if (localName == "Path") return 64.0f;
    if (localName == "Border") return 120.0f;
    return 180.0f;
}

} // namespace

XamlDesignerController::XamlDesignerController(EditorTransactionBus& transactionBus)
    : transactionBus_(transactionBus), session_(transactionBus) {}

bool XamlDesignerController::LoadSource(std::string xamlText, std::string* outError) {
    selectedElementId_ = -1;
    selectedElementIds_.clear();
    keyObjectElementId_ = -1;
    isolatedScopeElementId_ = -1;
    elementBounds_.clear();
    activeGuides_.clear();
    const bool ok = session_.LoadSource(std::move(xamlText), outError);
    return ok;
}

void XamlDesignerController::EnsureDesignTimeNamespacesInDom(aero::XamlDomDocument& dom) {
    const std::int32_t rootId = dom.RootElementId();
    const auto* rootEl = dom.GetElement(rootId);
    if (!rootEl) return;

    bool hasXmlnsD = false;
    bool hasXmlnsMc = false;
    std::string curIgnorable;
    bool hasIgnorableAttr = false;
    for (const auto& attr : rootEl->attributes) {
        if (attr.rawName == "xmlns:d") hasXmlnsD = true;
        else if (attr.rawName == "xmlns:mc") hasXmlnsMc = true;
        else if (attr.rawName == "mc:Ignorable" || (attr.prefix == "mc" && attr.localName == "Ignorable")) {
            hasIgnorableAttr = true;
            curIgnorable = attr.value;
        }
    }
    if (!hasXmlnsD) {
        (void)dom.SetAttributeInPlace(
            rootId, "xmlns:d", "http://schemas.microsoft.com/expression/blend/2008", nullptr);
    }
    if (!hasXmlnsMc) {
        (void)dom.SetAttributeInPlace(
            rootId, "xmlns:mc", "http://schemas.openxmlformats.org/markup-compatibility/2006", nullptr);
    }
    if (!hasIgnorableAttr) {
        (void)dom.SetAttributeInPlace(rootId, "mc:Ignorable", "d", nullptr);
    } else {
        bool hasDToken = false;
        std::size_t pos = 0u;
        while (pos < curIgnorable.size()) {
            while (pos < curIgnorable.size() && std::isspace(static_cast<unsigned char>(curIgnorable[pos]))) ++pos;
            std::size_t end = pos;
            while (end < curIgnorable.size() && !std::isspace(static_cast<unsigned char>(curIgnorable[end]))) ++end;
            if (end > pos && std::string_view(curIgnorable).substr(pos, end - pos) == "d") {
                hasDToken = true;
                break;
            }
            pos = end;
        }
        if (!hasDToken) {
            const std::string updated = curIgnorable.empty() ? "d" : (curIgnorable + " d");
            (void)dom.SetAttributeInPlace(rootId, "mc:Ignorable", updated, nullptr);
        }
    }
}

bool XamlDesignerController::IsResourceDictionaryRoot() const noexcept {
    const auto& dom = session_.Dom();
    const std::int32_t rootId = dom.RootElementId();
    if (rootId < 0) return false;
    const auto* rootEl = dom.GetElement(rootId);
    if (!rootEl) return false;
    const std::string_view tag = rootEl->localName.empty() ? std::string_view{rootEl->rawName}
                                                           : std::string_view{rootEl->localName};
    return tag == "ResourceDictionary";
}

XamlArtboardDesignSize XamlDesignerController::ResolveArtboardDesignSize(
    float fallbackW,
    float fallbackH) const noexcept {
    XamlArtboardDesignSize out{};
    out.width = std::max(16.0f, fallbackW);
    out.height = std::max(16.0f, fallbackH);
    out.isResourceDictionary = IsResourceDictionaryRoot();

    const auto& dom = session_.Dom();
    std::int32_t probeId = dom.RootElementId();
    if (isolatedScopeElementId_ >= 0 && dom.GetElement(isolatedScopeElementId_) != nullptr) {
        probeId = isolatedScopeElementId_;
        out.isResourceDictionary = false;
    }
    if (probeId < 0) {
        return out;
    }

    auto readExplicitAndDesign = [&](std::int32_t eid, bool& gotW, bool& gotH) {
        const auto* el = dom.GetElement(eid);
        if (!el) return;
        float parsed = 0.0f;
        for (const auto& attr : el->attributes) {
            if (!gotW && (attr.rawName == "d:DesignWidth" || (attr.prefix == "d" && attr.localName == "DesignWidth"))) {
                if (TryParseFloat(attr.value, parsed) && parsed > 1.0f) {
                    out.width = parsed;
                    gotW = true;
                }
            }
            if (!gotH && (attr.rawName == "d:DesignHeight" || (attr.prefix == "d" && attr.localName == "DesignHeight"))) {
                if (TryParseFloat(attr.value, parsed) && parsed > 1.0f) {
                    out.height = parsed;
                    gotH = true;
                }
            }
        }
        if (!gotW) {
            if (const auto wv = dom.GetAttributeValue(eid, "Width"); wv && TryParseFloat(*wv, parsed) && parsed > 1.0f) {
                out.width = parsed;
                gotW = true;
            }
        }
        if (!gotH) {
            if (const auto hv = dom.GetAttributeValue(eid, "Height"); hv && TryParseFloat(*hv, parsed) && parsed > 1.0f) {
                out.height = parsed;
                gotH = true;
            }
        }
    };

    bool gotW = false;
    bool gotH = false;
    readExplicitAndDesign(probeId, gotW, gotH);
    if ((!gotW || !gotH) && probeId != dom.RootElementId() && dom.RootElementId() >= 0) {
        if (const auto* scEl = dom.GetElement(probeId)) {
            for (const std::int32_t cid : scEl->children) {
                readExplicitAndDesign(cid, gotW, gotH);
                if (gotW && gotH) break;
            }
        }
    }
    out.hasExplicitSize = (gotW || gotH);
    out.width = std::max(16.0f, out.width);
    out.height = std::max(16.0f, out.height);
    return out;
}

bool XamlDesignerController::SetArtboardDesignSize(
    float width,
    float height,
    std::string mergeKey) {
    const float clampedW = std::clamp(std::round(width), 64.0f, 7680.0f);
    const float clampedH = std::clamp(std::round(height), 64.0f, 4320.0f);
    aero::XamlDomDocument working = session_.Dom();
    std::int32_t targetId = working.RootElementId();
    if (isolatedScopeElementId_ >= 0 && working.GetElement(isolatedScopeElementId_) != nullptr) {
        targetId = isolatedScopeElementId_;
    }
    if (targetId < 0 || working.GetElement(targetId) == nullptr) {
        return false;
    }
    EnsureDesignTimeNamespacesInDom(working);
    const std::string wStr = FormatCompactNumber(clampedW);
    const std::string hStr = FormatCompactNumber(clampedH);
    (void)working.SetAttributeInPlace(targetId, "d:DesignWidth", wStr, nullptr);
    (void)working.SetAttributeInPlace(targetId, "d:DesignHeight", hStr, nullptr);
    return session_.ApplySourcePatchFromDesigner(
        working.SourceText(), "Resize XAML Artboard (" + wStr + "x" + hStr + ")", std::move(mergeKey));
}

bool XamlDesignerController::EnterIsolationScope(std::int32_t elemId) noexcept {
    const auto& dom = session_.Dom();
    const auto* el = dom.GetElement(elemId);
    if (!el) {
        return false;
    }
    isolatedScopeElementId_ = elemId;
    std::int32_t initialSel = elemId;
    for (const std::int32_t cid : el->children) {
        if (const auto* ch = dom.GetElement(cid)) {
            const std::string cTag = ch->localName.empty() ? ch->rawName : ch->localName;
            if (!IsNonVisualXamlTag(cTag)) {
                initialSel = cid;
                break;
            }
        }
    }
    SelectElement(initialSel);
    return true;
}

void XamlDesignerController::ExitIsolationScope() noexcept {
    if (isolatedScopeElementId_ >= 0) {
        const std::int32_t prevScope = isolatedScopeElementId_;
        isolatedScopeElementId_ = -1;
        if (session_.Dom().GetElement(prevScope) != nullptr) {
            SelectElement(prevScope);
        }
    }
}

std::string XamlDesignerController::IsolatedScopeTitle() const {
    const auto& dom = session_.Dom();
    if (isolatedScopeElementId_ < 0) return {};
    const auto* el = dom.GetElement(isolatedScopeElementId_);
    if (!el) return {};
    const std::string tag = el->localName.empty() ? el->rawName : el->localName;
    std::string keyOrName = GetElementNameAttr(dom, isolatedScopeElementId_);
    if (keyOrName.empty()) {
        if (const auto k = dom.GetAttributeValue(isolatedScopeElementId_, "x:Key"); k && !k->empty()) {
            keyOrName = std::string(*k);
        }
    }
    std::string targetType;
    if (const auto tt = dom.GetAttributeValue(isolatedScopeElementId_, "TargetType"); tt && !tt->empty()) {
        targetType = std::string(*tt);
    }
    // Check ancestor Style for x:Key / TargetType when isolating a ControlTemplate inside a Setter
    for (std::int32_t p = el->parentId, guard = 0; p >= 0 && guard < 6; ++guard) {
        const auto* pEl = dom.GetElement(p);
        if (!pEl) break;
        const std::string pTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
        if (pTag == "Style") {
            if (keyOrName.empty()) {
                if (const auto sk = dom.GetAttributeValue(p, "x:Key"); sk && !sk->empty()) {
                    keyOrName = std::string(*sk);
                }
            }
            if (targetType.empty()) {
                if (const auto st = dom.GetAttributeValue(p, "TargetType"); st && !st->empty()) {
                    targetType = std::string(*st);
                }
            }
            break;
        }
        p = pEl->parentId;
    }

    std::string title = keyOrName.empty() ? tag : (keyOrName + " (" + tag + ")");
    if (!targetType.empty()) {
        title += " · " + targetType;
    }
    return title;
}

std::int32_t XamlDesignerController::SyncSelectionFromCodeCursor(
    std::int32_t line1Based,
    std::int32_t col1Based) noexcept {
    const std::int32_t id = session_.SyncSelectionFromCodeCursor(line1Based, col1Based);
    SelectElement(id);
    return selectedElementId_;
}

void XamlDesignerController::SelectElement(std::int32_t elementId) noexcept {
    selectedElementId_ = elementId;
    session_.SetSelectedElementId(elementId);
    selectedElementIds_.clear();
    if (elementId >= 0) {
        selectedElementIds_.push_back(elementId);
        keyObjectElementId_ = elementId;
    } else {
        keyObjectElementId_ = -1;
    }
}

void XamlDesignerController::ToggleSelectElement(std::int32_t elementId) noexcept {
    if (elementId < 0) return;
    const auto it = std::find(selectedElementIds_.begin(), selectedElementIds_.end(), elementId);
    if (it != selectedElementIds_.end()) {
        selectedElementIds_.erase(it);
        if (selectedElementIds_.empty()) {
            selectedElementId_ = -1;
            keyObjectElementId_ = -1;
            session_.SetSelectedElementId(-1);
        } else {
            if (selectedElementId_ == elementId) {
                selectedElementId_ = selectedElementIds_.back();
                session_.SetSelectedElementId(selectedElementId_);
            }
            if (keyObjectElementId_ == elementId) {
                keyObjectElementId_ = selectedElementIds_.front();
            }
        }
        return;
    }
    selectedElementIds_.push_back(elementId);
    selectedElementId_ = elementId;
    session_.SetSelectedElementId(elementId);
    if (keyObjectElementId_ < 0) {
        keyObjectElementId_ = selectedElementIds_.front();
    }
}

void XamlDesignerController::PromoteKeyObject(std::int32_t elementId) noexcept {
    if (elementId >= 0 && IsElementSelected(elementId)) {
        keyObjectElementId_ = elementId;
    }
}

bool XamlDesignerController::IsElementSelected(std::int32_t elementId) const noexcept {
    if (elementId < 0) return false;
    return std::find(selectedElementIds_.begin(), selectedElementIds_.end(), elementId) != selectedElementIds_.end();
}

// Map the native viewport's four corners onto the child's projected layout
// plane. Do not crop a skewed or rotated viewport by a fictitious local
// rectangle: a partially representable clip must not distort 3D handles.
static std::optional<aero::Rect> ScrollClipOnElementPlane(
    const aero::Rect& viewport, const aero::Matrix4x4& viewportToCanvas,
    const aero::Matrix4x4& layoutToCanvas) noexcept {
    if (viewport.width <= 0.0f || viewport.height <= 0.0f) return std::nullopt;
    const aero::Point corners[4]{
        {viewport.x, viewport.y},
        {viewport.x + viewport.width, viewport.y},
        {viewport.x + viewport.width, viewport.y + viewport.height},
        {viewport.x, viewport.y + viewport.height},
    };
    aero::Point local[4]{};
    for (std::size_t i = 0; i < 4; ++i) {
        const auto point = viewportToCanvas.ProjectPoint2D(corners[i]);
        if (!layoutToCanvas.InverseProjectScreenToLocalPlane(point, local[i]) ||
            !std::isfinite(local[i].x) || !std::isfinite(local[i].y)) return std::nullopt;
    }
    const auto near = [](float a, float b) { return std::fabs(a - b) <= 0.025f; };
    if (!near(local[0].x, local[3].x) || !near(local[1].x, local[2].x) ||
        !near(local[0].y, local[1].y) || !near(local[3].y, local[2].y)) return std::nullopt;
    const float x = std::min(local[0].x, local[2].x);
    const float y = std::min(local[0].y, local[2].y);
    return aero::Rect{x, y, std::fabs(local[2].x - local[0].x), std::fabs(local[2].y - local[0].y)};
}

static aero::Rect IntersectScrollRects(const aero::Rect& a, const aero::Rect& b) noexcept {
    const float x = std::max(a.x, b.x), y = std::max(a.y, b.y);
    return {x, y, std::max(0.0f, std::min(a.x + a.width, b.x + b.width) - x),
                 std::max(0.0f, std::min(a.y + a.height, b.y + b.height) - y)};
}

static aero::Rect CanvasBoundsOf(const DesignerElementBounds& b) noexcept {
    return b.canvas ? b.canvas->bounds : aero::Rect{b.x, b.y, b.width, b.height};
}

static bool CanvasPointHits(const DesignerElementBounds& b, float x, float y) noexcept {
    const auto r = CanvasBoundsOf(b);
    if (r.width <= 0.5f || r.height <= 0.5f ||
        x < r.x || x > r.x + r.width || y < r.y || y > r.y + r.height) {
        return false;
    }
    if (!b.canvas) return true;
    aero::Point p{};
    const auto& projection = *b.canvas;
    if (!projection.layoutToCanvas.InverseProjectScreenToLocalPlane({x, y}, p)) return false;
    const auto layout = projection.scrollVisibleLayoutRect.value_or(projection.layoutRect);
    constexpr float eps = 0.01f;
    return p.x >= layout.x - eps && p.x <= layout.x + layout.width + eps &&
           p.y >= layout.y - eps && p.y <= layout.y + layout.height + eps;
}

std::size_t XamlDesignerController::SelectElementsInRect(
    float x0,
    float y0,
    float x1,
    float y1,
    bool additive) {
    const float rx0 = std::min(x0, x1);
    const float ry0 = std::min(y0, y1);
    const float rx1 = std::max(x0, x1);
    const float ry1 = std::max(y0, y1);
    if ((rx1 - rx0) < 2.0f && (ry1 - ry0) < 2.0f) {
        if (!additive) {
            SelectElement(-1);
        }
        return selectedElementIds_.size();
    }

    const auto& dom = session_.Dom();
    const std::int32_t docRootId = dom.RootElementId();
    std::int32_t scopeRootId = docRootId;
    if (isolatedScopeElementId_ >= 0 && dom.GetElement(isolatedScopeElementId_) != nullptr) {
        scopeRootId = isolatedScopeElementId_;
    }

    auto isStrictlyInsideScope = [&](std::int32_t eid) noexcept -> bool {
        if (eid < 0 || eid == docRootId || eid == scopeRootId) return false;
        if (isolatedScopeElementId_ < 0) return true;
        std::int32_t cur = eid;
        for (int guard = 0; cur >= 0 && guard < 128; ++guard) {
            const auto* ce = dom.GetElement(cur);
            if (!ce) return false;
            if (ce->parentId == scopeRootId) return true;
            cur = ce->parentId;
        }
        return false;
    };

    auto hasVisibleChildren = [&](std::int32_t eid) noexcept -> bool {
        const auto* el = dom.GetElement(eid);
        if (!el) return false;
        for (const std::int32_t cid : el->children) {
            const auto* ch = dom.GetElement(cid);
            if (!ch) continue;
            const std::string& cTag = ch->localName.empty() ? ch->rawName : ch->localName;
            if (!IsNonVisualXamlTag(cTag) && IsElementEffectivelyVisible(cid)) {
                return true;
            }
        }
        return false;
    };

    auto isTransparentLayoutPanel = [&](std::int32_t eid) noexcept -> bool {
        const auto* el = dom.GetElement(eid);
        if (!el) return false;
        const std::string& tag = el->localName.empty() ? el->rawName : el->localName;
        if (!IsMultiChildPanelTag(tag) && tag != "ScrollViewer" && tag != "Viewbox") {
            return false;
        }
        return !dom.GetAttributeValue(eid, "Background").has_value();
    };

    std::vector<std::int32_t> rawMatched;
    std::unordered_set<std::int32_t> rawMatchedSet;
    for (const auto& b : elementBounds_) {
        if (!isStrictlyInsideScope(b.elementId)) continue;
        if (b.width <= 1.0f || b.height <= 1.0f) continue;
        if (!IsElementHitTestableInDom(b.elementId)) continue;

        const auto* el = dom.GetElement(b.elementId);
        if (!el) continue;
        const bool hasKids = hasVisibleChildren(b.elementId);
        if (el->parentId == docRootId && !CanFreelyMoveElement(b.elementId) && hasKids) {
            continue;
        }

        const auto r = CanvasBoundsOf(b);
        const bool intersects =
            (r.x < rx1) && ((r.x + r.width) > rx0) &&
            (r.y < ry1) && ((r.y + r.height) > ry0);
        if (!intersects) continue;

        const bool encloses =
            (r.x >= rx0 - 1.5f) && (r.y >= ry0 - 1.5f) &&
            ((r.x + r.width) <= rx1 + 1.5f) && ((r.y + r.height) <= ry1 + 1.5f);

        if (hasKids) {
            if (isTransparentLayoutPanel(b.elementId)) {
                continue;
            }
            if (!encloses) {
                continue;
            }
        }

        if (rawMatchedSet.insert(b.elementId).second) {
            rawMatched.push_back(b.elementId);
        }
    }

    // Keep top-most matched elements (skip descendants when an enclosing card/container is also matched)
    std::vector<std::int32_t> filtered;
    filtered.reserve(rawMatched.size());
    for (const std::int32_t eid : rawMatched) {
        bool ancestorMatched = false;
        const auto* el = dom.GetElement(eid);
        std::int32_t p = el ? el->parentId : -1;
        for (int guard = 0; p >= 0 && guard < 128; ++guard) {
            if (rawMatchedSet.count(p) > 0u) {
                ancestorMatched = true;
                break;
            }
            const auto* pe = dom.GetElement(p);
            p = pe ? pe->parentId : -1;
        }
        if (!ancestorMatched) {
            filtered.push_back(eid);
        }
    }

    if (!additive) {
        selectedElementIds_.clear();
        selectedElementId_ = -1;
        keyObjectElementId_ = -1;
        session_.SetSelectedElementId(-1);
    }

    for (const std::int32_t eid : filtered) {
        if (!IsElementSelected(eid)) {
            selectedElementIds_.push_back(eid);
        }
    }

    if (selectedElementIds_.empty()) {
        selectedElementId_ = -1;
        keyObjectElementId_ = -1;
        session_.SetSelectedElementId(-1);
    } else {
        selectedElementId_ = selectedElementIds_.back();
        session_.SetSelectedElementId(selectedElementId_);
        if (keyObjectElementId_ < 0 || !IsElementSelected(keyObjectElementId_)) {
            keyObjectElementId_ = selectedElementIds_.front();
        }
    }
    return selectedElementIds_.size();
}

int XamlDesignerController::ComputeElementDepth(std::int32_t elementId) const noexcept {
    int depth = 0;
    std::int32_t cur = elementId;
    int guard = 0;
    while (cur >= 0 && guard++ < 128) {
        const auto* el = session_.Dom().GetElement(cur);
        if (!el || el->parentId < 0) break;
        ++depth;
        cur = el->parentId;
    }
    return depth;
}

bool XamlDesignerController::IsNonVisualXamlTag(std::string_view tag) noexcept {
    if (tag.empty()) return true;
    if (tag.find('.') != std::string_view::npos) return true;
    if (tag == "ResourceDictionary" || tag == "Style" || tag == "Setter" ||
        tag == "ControlTemplate" || tag == "DataTemplate" || tag == "ItemsPanelTemplate" ||
        tag == "VisualStateGroup" || tag == "VisualState" || tag == "VisualTransition" ||
        tag == "Storyboard" || tag == "RowDefinition" || tag == "ColumnDefinition" ||
        tag == "GradientStop" || tag == "SolidColorBrush" || tag == "LinearGradientBrush" ||
        tag == "RadialGradientBrush" || tag == "ImageBrush" ||
        tag == "TransformGroup" || tag == "TranslateTransform" || tag == "ScaleTransform" ||
        tag == "RotateTransform" || tag == "SkewTransform" || tag == "MatrixTransform" ||
        tag == "DropShadowEffect" || tag == "BlurEffect" || tag == "KeySpline" ||
        tag == "Binding" || tag == "StaticResource" || tag == "DynamicResource" ||
        tag == "Trigger" || tag == "DataTrigger" || tag == "EventTrigger" ||
        tag == "MultiTrigger" || tag == "MultiDataTrigger" || tag == "Condition") {
        return true;
    }
    if (tag.find("Animation") != std::string_view::npos ||
        tag.find("KeyFrame") != std::string_view::npos ||
        tag.find("Trigger") != std::string_view::npos ||
        tag.find("Easing") != std::string_view::npos) {
        return true;
    }
    return false;
}

bool XamlDesignerController::IsElementDesignHidden(std::int32_t elementId) const noexcept {
    const auto& dom = session_.Dom();
    const auto* el = dom.GetElement(elementId);
    if (!el) return false;
    for (const auto& attr : el->attributes) {
        if ((attr.rawName == "d:IsHidden" || (attr.prefix == "d" && attr.localName == "IsHidden")) &&
            ToLowerCopy(TrimSv(attr.value)) == "true") {
            return true;
        }
    }
    return false;
}

bool XamlDesignerController::ToggleElementDesignHidden(std::int32_t elementId) {
    aero::XamlDomDocument working = session_.Dom();
    const auto* el = working.GetElement(elementId);
    if (!el) return false;

    bool currentlyHidden = false;
    std::string rawAttrName = "d:IsHidden";
    for (const auto& attr : el->attributes) {
        if (attr.rawName == "d:IsHidden" || (attr.prefix == "d" && attr.localName == "IsHidden")) {
            rawAttrName = attr.rawName;
            currentlyHidden = (ToLowerCopy(TrimSv(attr.value)) == "true");
            break;
        }
    }

    if (currentlyHidden) {
        if (!working.RemoveAttributeInPlace(elementId, rawAttrName, nullptr)) {
            return false;
        }
    } else {
        EnsureDesignTimeNamespacesInDom(working);
        if (!working.SetAttributeInPlace(elementId, "d:IsHidden", "True", nullptr)) {
            return false;
        }
    }
    return session_.ApplySourcePatchFromDesigner(
        working.SourceText(),
        currentlyHidden ? "Show Element at Design Time" : "Hide Element at Design Time (d:IsHidden)");
}

bool XamlDesignerController::IsElementEffectivelyVisible(std::int32_t elementId) const noexcept {
    const auto& dom = session_.Dom();
    if (elementId < 0 || dom.GetElement(elementId) == nullptr) {
        return false;
    }
    std::int32_t cur = elementId;
    for (int depth = 0; cur >= 0 && depth < 128; ++depth) {
        const auto* el = dom.GetElement(cur);
        if (!el) return false;
        if (IsElementDesignHidden(cur)) {
            return false;
        }
        if (const auto vis = dom.GetAttributeValue(cur, "Visibility")) {
            const std::string low = ToLowerCopy(TrimSv(*vis));
            if (low == "collapsed" || low == "hidden") {
                return false;
            }
        }
        cur = el->parentId;
    }
    return true;
}

bool XamlDesignerController::IsElementHitTestableInDom(std::int32_t elementId) const noexcept {
    const auto& dom = session_.Dom();
    const auto* el = dom.GetElement(elementId);
    if (!el) return false;
    const std::string& tag = el->localName.empty() ? el->rawName : el->localName;
    if (IsNonVisualXamlTag(tag)) return false;
    if (!IsElementEffectivelyVisible(elementId)) return false;
    if (IsElementLocked(elementId)) return false;
    if (const auto htv = dom.GetAttributeValue(elementId, "IsHitTestVisible")) {
        if (ToLowerCopy(TrimSv(*htv)) == "false") {
            return false;
        }
    }
    return true;
}

std::string XamlDesignerController::GetParentContainerTag(std::int32_t elementId) const {
    const auto& dom = session_.Dom();
    const auto* el = dom.GetElement(elementId);
    if (!el || el->parentId < 0) return {};
    const auto* pEl = dom.GetElement(el->parentId);
    if (!pEl) return {};
    return pEl->localName.empty() ? pEl->rawName : pEl->localName;
}

bool XamlDesignerController::CanFreelyMoveElement(std::int32_t elementId) const noexcept {
    const auto& dom = session_.Dom();
    if (elementId < 0 || elementId == dom.RootElementId() || elementId == isolatedScopeElementId_) {
        return false;
    }
    if (IsElementLocked(elementId) || !IsElementEffectivelyVisible(elementId)) return false;
    const auto* el = dom.GetElement(elementId);
    if (!el || el->parentId < 0) return false;
    const auto* pEl = dom.GetElement(el->parentId);
    if (!pEl) return false;
    const std::string& pTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
    if (pTag == "StackPanel" || pTag == "WrapPanel" || pTag == "DockPanel" || pTag == "UniformGrid") {
        return false;
    }
    if (pTag == "Canvas") {
        return true;
    }
    if (pTag == "Grid" || pTag == "Border" || pTag == "Window" || pTag == "UserControl" ||
        pTag == "Page" || pTag == "ContentControl" || pTag == "ScrollViewer" || pTag == "Viewbox") {
        // Primary full-window root layout host (e.g. <Window><Grid>...</Grid></Window>) stays stage-anchored
        // so dragging empty stage space draws a marquee instead of shifting the entire screen layout.
        if (el->parentId == dom.RootElementId() &&
            (pTag == "Window" || pTag == "UserControl" || pTag == "Page")) {
            const std::string& elTag = el->localName.empty() ? el->rawName : el->localName;
            if (IsMultiChildPanelTag(elTag) &&
                !dom.GetAttributeValue(elementId, "Width").has_value() &&
                !dom.GetAttributeValue(elementId, "Height").has_value()) {
                const std::string ha = ToLowerCopy(TrimSv(
                    dom.GetAttributeValue(elementId, "HorizontalAlignment").value_or("stretch")));
                const std::string va = ToLowerCopy(TrimSv(
                    dom.GetAttributeValue(elementId, "VerticalAlignment").value_or("stretch")));
                if (ha == "stretch" && va == "stretch") {
                    return false;
                }
            }
        }
        return true;
    }
    return false;
}

std::size_t XamlDesignerController::SyncVisualBoundsFromAppHost(
    const aero::AeroAppHost& host,
    aero::VisualNodeId previewRootNode,
    aero::VisualNodeId originNode) {
    elementBounds_.clear();

    const aero::VisualWorld& world = host.World();
    const aero::VisualNodeId effectiveRoot = previewRootNode.IsValid()
        ? previewRootNode
        : host.RootVisualNode();
    if (!effectiveRoot.IsValid() || !world.IsAlive(effectiveRoot)) {
        return 0u;
    }

    const auto& dom = session_.Dom();
    if (dom.ElementCount() == 0u) {
        return 0u;
    }

    // Collect every VisualNodeId in the preview subtree so name matches stay scoped to previewRootNode
    std::unordered_set<std::uint64_t> subtreeVisuals;
    std::vector<aero::VisualNodeId> bfs;
    bool subtreeHasScriptOwners = false;
    bfs.push_back(effectiveRoot);
    subtreeVisuals.insert(PackVisualId(effectiveRoot));
    for (std::size_t i = 0u; i < bfs.size(); ++i) {
        const aero::VisualNode* n = world.GetNode(bfs[i]);
        if (!n) continue;
        if (n->hasScriptOwner && n->scriptOwner.valid()) {
            subtreeHasScriptOwners = true;
        }
        for (const aero::VisualNodeId childId : n->children) {
            if (!childId.IsValid() || !world.IsAlive(childId)) continue;
            if (subtreeVisuals.insert(PackVisualId(childId)).second) {
                bfs.push_back(childId);
            }
        }
    }

    const aero::VisualNodeId originRef =
        (originNode.IsValid() && world.IsAlive(originNode)) ? originNode : effectiveRoot;
    const float rootOriginX = world.GetLayoutRectScalar(originRef, aero::VisualLayoutRectQuery::X);
    const float rootOriginY = world.GetLayoutRectScalar(originRef, aero::VisualLayoutRectQuery::Y);

    // The designer host's transform includes editor zoom/pan; do not bake it into
    // design-space geometry. The *document's* nested Viewbox/3D transforms must remain.
    const auto* originVisual = world.GetNode(originRef);
    aero::Matrix2D screenToCanvas{};
    bool canProjectToCanvas = originVisual && !originVisual->layout.hasPerspective3D &&
        originVisual->layout.worldTransform.TryInvert(screenToCanvas);
    screenToCanvas.tx -= rootOriginX;
    screenToCanvas.ty -= rootOriginY;
    const auto visualToCanvas = [&](const aero::VisualNode& node) {
        const auto nodeToScreen = node.layout.hasPerspective3D
            ? node.WorldMatrix3D() : aero::Matrix4x4::FromMatrix2D(node.layout.worldTransform);
        return aero::Matrix4x4::ComposePlanarHomography(
            aero::Matrix4x4::FromMatrix2D(screenToCanvas), nodeToScreen);
    };

    // Track explicit DOM x:Name / Name values so internal template PART_* nodes are never misattributed
    std::unordered_set<std::string> domDeclaredNames;
    for (const auto& el : dom.Elements()) {
        const std::string n = GetElementNameAttr(dom, el.id);
        if (!n.empty()) domDeclaredNames.insert(n);
    }

    auto readScriptString = [&](aero::ObjectRef obj, std::string_view memberName, std::string& outStr) -> bool {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(obj, memberName, v)) return false;
        if (const auto* sv = std::get_if<aero::StringValue>(&v)) {
            outStr = sv->str();
            return true;
        }
        if (const auto* sp = std::get_if<std::string>(&v)) {
            outStr = *sp;
            return true;
        }
        if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v);
            ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
            if (const auto sv = host.Domains().stringViewAcrossDomains(*ref)) {
                outStr.assign(sv->data(), sv->size());
                return true;
            }
        }
        return false;
    };

    // Detect internal Control template chrome (e.g. UserControl/Window PART_ContentPresenter, Button Border)
    // so DOM children step THROUGH template chrome and bind 1:1 to real logical UIElements.
    std::unordered_map<std::uint64_t, bool> templateChromeCache;
    auto isTemplateChrome = [&](aero::VisualNodeId vid) -> bool {
        const std::uint64_t packed = PackVisualId(vid);
        if (const auto it = templateChromeCache.find(packed); it != templateChromeCache.end()) {
            return it->second;
        }
        bool chrome = false;
        const aero::VisualNode* n = world.GetNode(vid);
        if (!n) {
            chrome = true;
        } else if (n->hasScriptOwner && n->scriptOwner.valid()) {
            aero::UnifiedValue tpVal{};
            if (host.ReadScriptMember(n->scriptOwner, "_templatedParent", tpVal) ||
                host.ReadScriptMember(n->scriptOwner, "TemplatedParent", tpVal)) {
                if (const auto* tpRef = std::get_if<aero::ObjectRef>(&tpVal); tpRef && tpRef->valid()) {
                    chrome = true;
                }
            }
            if (!chrome) {
                std::string ownerName;
                if (readScriptString(n->scriptOwner, "Name", ownerName) &&
                    ownerName.rfind("PART_", 0u) == 0u &&
                    domDeclaredNames.count(ownerName) == 0u) {
                    chrome = true;
                }
            }
        } else if (subtreeHasScriptOwners) {
            chrome = true;
        }
        templateChromeCache[packed] = chrome;
        return chrome;
    };

    const auto prog = host.Program();
    auto getVisualRuntimeTypeName = [&](aero::VisualNodeId vid) -> std::string {
        if (!prog) return {};
        const aero::VisualNode* n = world.GetNode(vid);
        if (!n || !n->hasScriptOwner || !n->scriptOwner.valid()) return {};
        aero::ManagedHeap* heap = host.Domains().heapForObject(n->scriptOwner);
        if (!heap || !heap->isAlive(n->scriptOwner)) return {};
        const aero::SymbolId tid = heap->objectTypeIdFast(n->scriptOwner);
        if (tid == 0u) return {};
        const auto* tsym = prog->resolveType(tid);
        if (!tsym || tsym->name.empty()) return {};
        std::string name = tsym->name;
        const std::size_t sep = name.find_last_of(".:");
        if (sep != std::string::npos && sep + 1u < name.size()) {
            name = name.substr(sep + 1u);
        }
        return name;
    };

    auto scoreVisualForDomTag = [&](std::string_view domTag, aero::VisualNodeId vid) -> int {
        const aero::VisualNode* n = world.GetNode(vid);
        if (!n) return -100;
        const std::string rtType = getVisualRuntimeTypeName(vid);
        if (!rtType.empty()) {
            if (rtType == domTag) return 10;
            // ControlTemplate/ContentControl subclasses or shapes still never cross incompatible families
            if (rtType == "ContentPresenter" && domTag != "ContentPresenter") return -10;
        }
        // Structural VisualKind / LayoutMode compatibility (works in both Bytecode and AOT modes)
        if (domTag == "Path" || domTag == "Rectangle" || domTag == "Ellipse" || domTag == "Line") {
            return (n->kind == aero::VisualKind::Vector) ? 5 : -5;
        }
        if (domTag == "TextBlock") {
            return (n->kind == aero::VisualKind::Text) ? 5 : -5;
        }
        if (domTag == "Image" || domTag == "RenderTargetView") {
            return (n->kind == aero::VisualKind::Image) ? 5 : -5;
        }
        if (domTag == "StackPanel") return (n->layout.layoutMode == aero::LayoutMode::Stack) ? 5 : -5;
        if (domTag == "Grid") return (n->layout.layoutMode == aero::LayoutMode::Grid) ? 5 : -5;
        if (domTag == "Canvas") return (n->layout.layoutMode == aero::LayoutMode::Canvas) ? 5 : -5;
        if (domTag == "WrapPanel") return (n->layout.layoutMode == aero::LayoutMode::Wrap) ? 5 : -5;
        if (domTag == "DockPanel") return (n->layout.layoutMode == aero::LayoutMode::Dock) ? 5 : -5;
        if (domTag == "UniformGrid") return (n->layout.layoutMode == aero::LayoutMode::UniformGrid) ? 5 : -5;
        if (domTag == "Viewbox") return (n->layout.layoutMode == aero::LayoutMode::Viewbox) ? 5 : -5;
        if (domTag == "ScrollViewer") return (n->layout.layoutMode == aero::LayoutMode::ScrollViewport) ? 5 : -5;
        return 0;
    };

    // Determine the logical root DOM element mounted as previewRoot (supports Template Scope Isolation)
    std::int32_t domRootId = dom.RootElementId();
    if (isolatedScopeElementId_ >= 0) {
        if (const auto* isoEl = dom.GetElement(isolatedScopeElementId_)) {
            domRootId = isolatedScopeElementId_;
            const std::string& isoTag = isoEl->localName.empty() ? isoEl->rawName : isoEl->localName;
            if (IsNonVisualXamlTag(isoTag)) {
                for (const std::int32_t cid : isoEl->children) {
                    if (const auto* ch = dom.GetElement(cid)) {
                        const std::string& cTag = ch->localName.empty() ? ch->rawName : ch->localName;
                        if (!IsNonVisualXamlTag(cTag)) {
                            domRootId = cid;
                            break;
                        }
                    }
                }
            }
        }
    }

    auto isInDomRootSubtree = [&](std::int32_t elemId) -> bool {
        if (domRootId < 0) return false;
        std::int32_t cur = elemId;
        for (int depth = 0; cur >= 0 && depth < 128; ++depth) {
            if (cur == domRootId) return true;
            const auto* el = dom.GetElement(cur);
            cur = el ? el->parentId : -1;
        }
        return false;
    };

    // The isolated template's outer declaration is intentionally nonvisual.
    // Do not filter its actually mounted descendants out of Stage bounds.
    auto isVisualDomElement = [&](std::int32_t elemId) -> bool {
        std::int32_t cur = elemId;
        for (int depth = 0; cur >= 0 && depth < 128; ++depth) {
            const auto* el = dom.GetElement(cur);
            if (!el) return false;
            const std::string& tag = el->localName.empty() ? el->rawName : el->localName;
            if (IsNonVisualXamlTag(tag)) return false;
            if (cur == domRootId) return true;
            cur = el->parentId;
        }
        return false;
    };

    std::unordered_map<std::int32_t, aero::VisualNodeId> elemToVisual;
    std::unordered_set<std::uint64_t> claimedVisuals;

    // An isolated template can legally reuse a name used elsewhere in the
    // file or in the Studio shell. Index exact owners within its own mount.
    std::unordered_map<std::string, aero::VisualNodeId> isolatedOwners;
    if (isolatedScopeElementId_ >= 0 && previewRootNode.IsValid()) {
        for (const auto nodeId : bfs) {
            const auto* node = world.GetNode(nodeId);
            if (!node || !node->hasScriptOwner || !node->scriptOwner.valid()) continue;
            std::string name;
            if (!readScriptString(node->scriptOwner, "Name", name) ||
                domDeclaredNames.count(name) == 0 || (nodeId != effectiveRoot && isTemplateChrome(nodeId))) continue;
            auto [it, unique] = isolatedOwners.emplace(std::move(name), nodeId);
            if (!unique) it->second = {};
        }
    }
    // Pass 1: Exact x:Name / Name matches, skipping control template chrome.
    for (const auto& el : dom.Elements()) {
        if (!isInDomRootSubtree(el.id)) continue;
        if (el.id != domRootId && !isVisualDomElement(el.id)) continue;
        const std::string name = GetElementNameAttr(dom, el.id);
        if (name.empty()) continue;
        const auto owner = isolatedOwners.find(name);
        const aero::VisualNodeId visId = isolatedScopeElementId_ >= 0 && previewRootNode.IsValid()
            ? (owner == isolatedOwners.end() ? aero::VisualNodeId{} : owner->second)
            : host.FindVisualByOwnerName(name);
        if (!visId.IsValid() || !world.IsAlive(visId)) continue;
        if (previewRootNode.IsValid() && subtreeVisuals.count(PackVisualId(visId)) == 0u) {
            continue;
        }
        if (visId != effectiveRoot && isTemplateChrome(visId)) {
            continue;
        }
        elemToVisual[el.id] = visId;
        claimedVisuals.insert(PackVisualId(visId));
    }

    // Pass 2: Root binding
    if (domRootId >= 0 && elemToVisual.find(domRootId) == elemToVisual.end()) {
        elemToVisual[domRootId] = effectiveRoot;
        claimedVisuals.insert(PackVisualId(effectiveRoot));
    }

    // Collect direct logical visual children of parentVis by stepping THROUGH internal template chrome
    // (such as UserControl/Window PART_ContentPresenter, Button Border, ScrollContentPresenter)
    // and STOPPING at each non-template UIElement boundary.
    std::function<void(aero::VisualNodeId, std::vector<aero::VisualNodeId>&, int)> collectLogicalChildren =
        [&](aero::VisualNodeId curVis, std::vector<aero::VisualNodeId>& outKids, int depthGuard) {
            if (depthGuard > 16) return;
            const aero::VisualNode* pNode = world.GetNode(curVis);
            if (!pNode) return;
            for (const aero::VisualNodeId cid : pNode->children) {
                if (!cid.IsValid() || !world.IsAlive(cid)) continue;
                if (isTemplateChrome(cid)) {
                    collectLogicalChildren(cid, outKids, depthGuard + 1);
                } else {
                    outKids.push_back(cid);
                }
            }
        };

    // Pass 3: 1-to-1 structural child matching across ALL visual DOM elements (including Collapsed/Hidden
    // elements so sibling indices never shift when an earlier sibling is hidden!).
    for (const auto& el : dom.Elements()) {
        if (!isInDomRootSubtree(el.id)) continue;
        if (el.id == domRootId) continue;
        if (!isVisualDomElement(el.id)) continue;
        if (elemToVisual.find(el.id) != elemToVisual.end()) continue;
        if (el.parentId < 0) continue;
        const auto pIt = elemToVisual.find(el.parentId);
        if (pIt == elemToVisual.end()) continue;

        std::vector<aero::VisualNodeId> logicalKids;
        collectLogicalChildren(pIt->second, logicalKids, 0);

        const std::string& elTag = el.localName.empty() ? el.rawName : el.localName;
        aero::VisualNodeId bestMatch{};
        int bestScore = -1000;
        for (const auto cid : logicalKids) {
            if (claimedVisuals.count(PackVisualId(cid)) != 0u) continue;
            const int sc = scoreVisualForDomTag(elTag, cid);
            if (sc > bestScore) {
                bestScore = sc;
                bestMatch = cid;
                if (sc >= 10) break; // Exact runtime type match in DOM order
            }
        }
        if (bestMatch.IsValid() && bestScore >= 0) {
            elemToVisual[el.id] = bestMatch;
            claimedVisuals.insert(PackVisualId(bestMatch));
        } else if (bestMatch.IsValid() && !prog) {
            // Fallback for custom controls if no type info exists
            elemToVisual[el.id] = bestMatch;
            claimedVisuals.insert(PackVisualId(bestMatch));
        }
    }

    auto isVisualEffectivelyVisible = [&](aero::VisualNodeId vid) -> bool {
        aero::VisualNodeId cur = vid;
        for (int guard = 0; cur.IsValid() && guard < 128; ++guard) {
            const aero::VisualNode* n = world.GetNode(cur);
            if (!n) return false;
            if (n->layout.visibility != aero::Visibility::Visible) {
                return false;
            }
            if (cur == effectiveRoot) break;
            cur = n->parent;
        }
        return true;
    };

    // Pass 4: Emit bounds ONLY for effectively visible elements (hidden/collapsed elements & their
    // descendants are excluded so they never show adorners, jump position, or receive canvas hit-tests).
    elementBounds_.reserve(elemToVisual.size());
    for (const auto& el : dom.Elements()) {
        const auto it = elemToVisual.find(el.id);
        if (it == elemToVisual.end()) continue;
        if (!IsElementEffectivelyVisible(el.id)) continue;

        const aero::VisualNodeId visId = it->second;
        if (!isVisualEffectivelyVisible(visId)) continue;

        const aero::VisualNode* visNode = world.GetNode(visId);
        if (!visNode) continue;

        const float w = world.GetLayoutRectScalar(visId, aero::VisualLayoutRectQuery::Width);
        const float h = world.GetLayoutRectScalar(visId, aero::VisualLayoutRectQuery::Height);
        if (!visNode->layout.hasValidArrange && w <= 0.0f && h <= 0.0f) {
            continue;
        }

        DesignerElementBounds b{};
        b.elementId = el.id;
        b.tagName = el.localName.empty() ? el.rawName : el.localName;
        b.xName = GetElementNameAttr(dom, el.id);
        b.x = world.GetLayoutRectScalar(visId, aero::VisualLayoutRectQuery::X) - rootOriginX;
        b.y = world.GetLayoutRectScalar(visId, aero::VisualLayoutRectQuery::Y) - rootOriginY;
        b.width = w;
        b.height = h;
        b.depth = ComputeElementDepth(el.id);
        b.zOrder = visNode->layout.zIndex;
        if (const auto zi = dom.GetAttributeValue(el.id, "Panel.ZIndex")) {
            float zf = 0.0f;
            if (TryParseFloat(*zi, zf)) {
                b.zOrder = static_cast<int>(std::lround(zf));
            }
        }
        b.visualNodeId = visId;
        if (canProjectToCanvas && visNode->layout.hasValidArrange) {
            DesignerCanvasProjection projected{};
            projected.layoutRect = visNode->layout.layoutRect;
            projected.layoutToCanvas = visualToCanvas(*visNode);
            auto visible = projected.layoutRect;
            for (auto ancestor = visNode->parent; visId != effectiveRoot &&
                 ancestor.IsValid() && ancestor != originRef;) {
                const auto* node = world.GetNode(ancestor);
                if (!node) break;
                if (node->layout.layoutMode == aero::LayoutMode::ScrollViewport && node->layout.hasValidArrange) {
                    if (const auto clip = ScrollClipOnElementPlane(
                            node->layout.layoutRect, visualToCanvas(*node), projected.layoutToCanvas)) {
                        visible = IntersectScrollRects(visible, *clip);
                    }
                }
                if (ancestor == effectiveRoot) break;
                ancestor = node->parent;
            }
            if (std::fabs(visible.x - projected.layoutRect.x) > 0.025f ||
                std::fabs(visible.y - projected.layoutRect.y) > 0.025f ||
                projected.layoutRect.width - visible.width > 0.025f ||
                projected.layoutRect.height - visible.height > 0.025f) {
                projected.scrollVisibleLayoutRect = visible;
            }
            const auto outline = projected.scrollVisibleLayoutRect.value_or(projected.layoutRect);
            projected.bounds = outline.width > 0.0f && outline.height > 0.0f
                ? projected.layoutToCanvas.TransformRectBounds(outline)
                : aero::Rect{};
            projected.adornerBounds = projected.bounds;
            if (!visNode->layout.hasPerspective3D && !projected.scrollVisibleLayoutRect) {
                XamlElementTransform2D authored{};
                // The existing editor rotation handles still draw the current authored 2D
                // angle themselves. Supply their unrotated box in that specific case.
                if (GetElementTransform2D(el.id, authored) && std::fabs(authored.angleDeg) > 0.05f) {
                    if (const auto* parent = world.GetNode(visNode->parent)) {
                        projected.adornerBounds = visualToCanvas(*parent).TransformRectBounds(projected.layoutRect);
                    }
                }
            }
            if (std::isfinite(projected.bounds.x) && std::isfinite(projected.bounds.y) &&
                std::isfinite(projected.bounds.width) && std::isfinite(projected.bounds.height)) {
                b.canvas = projected;
            }
        }

        // Only synthesize Canvas.Left/Canvas.Top when live layout hasn't arranged the node yet
        if (!visNode->layout.hasValidArrange && el.parentId >= 0) {
            if (const auto* pEl = dom.GetElement(el.parentId)) {
                const std::string pTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
                if (pTag == "Canvas") {
                    const auto* pb = FindElementBounds(el.parentId);
                    const float pOriginX = pb ? pb->x : 0.0f;
                    const float pOriginY = pb ? pb->y : 0.0f;
                    float clVal = 0.0f;
                    if (const auto cl = dom.GetAttributeValue(el.id, "Canvas.Left"); cl && TryParseFloat(*cl, clVal)) {
                        b.x = pOriginX + clVal;
                    }
                    float ctVal = 0.0f;
                    if (const auto ct = dom.GetAttributeValue(el.id, "Canvas.Top"); ct && TryParseFloat(*ct, ctVal)) {
                        b.y = pOriginY + ctVal;
                    }
                }
            }
        }
        elementBounds_.push_back(std::move(b));
    }

    return elementBounds_.size();
}

std::size_t XamlDesignerController::ComputeFallbackVisualBounds(float canvasWidth, float canvasHeight) {
    elementBounds_.clear();
    const auto& dom = session_.Dom();
    std::int32_t rootId = dom.RootElementId();
    if (isolatedScopeElementId_ >= 0) {
        if (const auto* isoEl = dom.GetElement(isolatedScopeElementId_)) {
            rootId = isolatedScopeElementId_;
            const std::string isoTag = isoEl->localName.empty() ? isoEl->rawName : isoEl->localName;
            if (IsNonVisualXamlTag(isoTag)) {
                for (const std::int32_t cid : isoEl->children) {
                    if (const auto* ch = dom.GetElement(cid)) {
                        const std::string cTag = ch->localName.empty() ? ch->rawName : ch->localName;
                        if (!IsNonVisualXamlTag(cTag)) {
                            rootId = cid;
                            break;
                        }
                    }
                }
            }
        } else {
            isolatedScopeElementId_ = -1;
        }
    }
    if (rootId < 0) return 0u;

    struct LayoutResult {
        float x = 0.0f;
        float y = 0.0f;
        float w = 0.0f;
        float h = 0.0f;
        bool occupiesSpace = false;
    };

    std::function<LayoutResult(std::int32_t, float, float, float, float, int)> layoutRec =
        [&](std::int32_t elId, float slotX, float slotY, float availW, float availH, int depth) -> LayoutResult {
            const auto* el = dom.GetElement(elId);
            if (!el) return LayoutResult{};

            const std::string tag = el->localName.empty() ? el->rawName : el->localName;
            if (depth > 0 && IsNonVisualXamlTag(tag)) {
                return LayoutResult{};
            }

            // Respect Visibility="Collapsed" (occupies no space, no bounds) and Visibility="Hidden"
            // (reserves space in flow layout, emits no visible bounds or visible children).
            bool isHiddenOnly = IsElementDesignHidden(elId);
            if (const auto visAttr = dom.GetAttributeValue(elId, "Visibility")) {
                const std::string lowVis = ToLowerCopy(TrimSv(*visAttr));
                if (lowVis == "collapsed") {
                    return LayoutResult{};
                }
                if (lowVis == "hidden") {
                    isHiddenOnly = true;
                }
            }

            ParsedThickness margin{};
            if (const auto mAttr = dom.GetAttributeValue(elId, "Margin")) {
                margin = ParseThicknessAttr(*mAttr);
            }
            ParsedThickness padding{};
            if (const auto pAttr = dom.GetAttributeValue(elId, "Padding")) {
                padding = ParseThicknessAttr(*pAttr);
            }

            std::string parentTag;
            if (el->parentId >= 0) {
                if (const auto* pEl = dom.GetElement(el->parentId)) {
                    parentTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
                }
            }
            const bool parentIsStack = (parentTag == "StackPanel");
            bool parentStackHoriz = false;
            if (parentIsStack) {
                if (const auto ori = dom.GetAttributeValue(el->parentId, "Orientation")) {
                    parentStackHoriz = (ToLowerCopy(TrimSv(*ori)) == "horizontal");
                }
            }

            std::string hAlign = "stretch";
            if (const auto ha = dom.GetAttributeValue(elId, "HorizontalAlignment")) {
                hAlign = ToLowerCopy(TrimSv(*ha));
            } else if (!IsMultiChildPanelTag(tag) && tag != "Border" && tag != "UserControl" && tag != "Window" && el->parentId >= 0) {
                hAlign = (parentIsStack && !parentStackHoriz) ? "stretch" : "left";
            }

            std::string vAlign = "stretch";
            if (const auto va = dom.GetAttributeValue(elId, "VerticalAlignment")) {
                vAlign = ToLowerCopy(TrimSv(*va));
            } else if (!IsMultiChildPanelTag(tag) && tag != "Border" && tag != "UserControl" && tag != "Window" && el->parentId >= 0) {
                vAlign = (parentIsStack && parentStackHoriz) ? "stretch" : "top";
            }

            float w = availW - margin.left - margin.right;
            float h = availH - margin.top - margin.bottom;
            bool explicitW = false;
            bool explicitH = false;
            if (const auto wAttr = dom.GetAttributeValue(elId, "Width")) {
                if (TryParseFloat(*wAttr, w)) explicitW = true;
            }
            if (const auto hAttr = dom.GetAttributeValue(elId, "Height")) {
                if (TryParseFloat(*hAttr, h)) explicitH = true;
            }

            if (!explicitW && el->parentId >= 0 && (hAlign != "stretch" || (parentIsStack && parentStackHoriz))) {
                w = std::min(std::max(16.0f, w), DefaultControlWidth(tag));
            }
            if (!explicitH && el->parentId >= 0 && (vAlign != "stretch" || (parentIsStack && !parentStackHoriz))) {
                h = std::min(std::max(16.0f, h), DefaultControlHeight(tag));
            }
            w = std::max(8.0f, w);
            h = std::max(8.0f, h);

            float x = slotX + margin.left;
            float y = slotY + margin.top;
            if (el->parentId >= 0 && parentTag != "Canvas") {
                if (hAlign == "center" || (hAlign == "stretch" && explicitW && w < availW - margin.left - margin.right)) {
                    x = slotX + (availW - w) * 0.5f + (margin.left - margin.right) * 0.5f;
                } else if (hAlign == "right") {
                    x = slotX + availW - margin.right - w;
                }
                if (vAlign == "center" || (vAlign == "stretch" && explicitH && !parentIsStack && h < availH - margin.top - margin.bottom)) {
                    y = slotY + (availH - h) * 0.5f + (margin.top - margin.bottom) * 0.5f;
                } else if (vAlign == "bottom") {
                    y = slotY + availH - margin.bottom - h;
                }
            }

            if (const auto cl = dom.GetAttributeValue(elId, "Canvas.Left")) {
                float clVal = 0.0f;
                if (TryParseFloat(*cl, clVal)) x = slotX + clVal;
            }
            if (const auto ct = dom.GetAttributeValue(elId, "Canvas.Top")) {
                float ctVal = 0.0f;
                if (TryParseFloat(*ct, ctVal)) y = slotY + ctVal;
            }

            const LayoutResult selfRes{x, y, w, h, true};
            if (isHiddenOnly) {
                return selfRes;
            }

            DesignerElementBounds b{};
            b.elementId = elId;
            b.tagName = tag;
            b.xName = GetElementNameAttr(dom, elId);
            b.x = x;
            b.y = y;
            b.width = w;
            b.height = h;
            b.depth = depth;
            if (const auto zi = dom.GetAttributeValue(elId, "Panel.ZIndex")) {
                float zf = 0.0f;
                if (TryParseFloat(*zi, zf)) {
                    b.zOrder = static_cast<int>(std::lround(zf));
                }
            }
            elementBounds_.push_back(b);

            const float innerX = x + padding.left;
            const float innerY = y + padding.top;
            const float innerW = std::max(8.0f, w - padding.left - padding.right);
            const float innerH = std::max(8.0f, h - padding.top - padding.bottom);

            if (tag == "Grid") {
                const auto tracks = InspectGridTracks(elId, canvasWidth, canvasHeight);
                std::vector<XamlGridTrackInfo> cols;
                std::vector<XamlGridTrackInfo> rows;
                for (const auto& tr : tracks) {
                    if (tr.isColumn) cols.push_back(tr);
                    else rows.push_back(tr);
                }
                for (const std::int32_t childId : el->children) {
                    const auto* chEl = dom.GetElement(childId);
                    if (!chEl) continue;
                    const std::string chTag = chEl->localName.empty() ? chEl->rawName : chEl->localName;
                    if (IsNonVisualXamlTag(chTag)) continue;
                    int rIdx = 0, cIdx = 0, rSpan = 1, cSpan = 1;
                    float tmpF = 0.0f;
                    if (const auto gr = dom.GetAttributeValue(childId, "Grid.Row"); gr && TryParseFloat(*gr, tmpF)) rIdx = std::max(0, static_cast<int>(tmpF));
                    if (const auto gc = dom.GetAttributeValue(childId, "Grid.Column"); gc && TryParseFloat(*gc, tmpF)) cIdx = std::max(0, static_cast<int>(tmpF));
                    if (const auto grs = dom.GetAttributeValue(childId, "Grid.RowSpan"); grs && TryParseFloat(*grs, tmpF)) rSpan = std::max(1, static_cast<int>(tmpF));
                    if (const auto gcs = dom.GetAttributeValue(childId, "Grid.ColumnSpan"); gcs && TryParseFloat(*gcs, tmpF)) cSpan = std::max(1, static_cast<int>(tmpF));

                    float cellX = innerX, cellW = innerW;
                    if (!cols.empty()) {
                        const int c0 = std::min(cIdx, static_cast<int>(cols.size()) - 1);
                        const int c1 = std::min(c0 + cSpan - 1, static_cast<int>(cols.size()) - 1);
                        cellX = x + cols[static_cast<std::size_t>(c0)].startPx;
                        cellW = (cols[static_cast<std::size_t>(c1)].startPx + cols[static_cast<std::size_t>(c1)].lengthPx) - cols[static_cast<std::size_t>(c0)].startPx;
                    }
                    float cellY = innerY, cellH = innerH;
                    if (!rows.empty()) {
                        const int r0 = std::min(rIdx, static_cast<int>(rows.size()) - 1);
                        const int r1 = std::min(r0 + rSpan - 1, static_cast<int>(rows.size()) - 1);
                        cellY = y + rows[static_cast<std::size_t>(r0)].startPx;
                        cellH = (rows[static_cast<std::size_t>(r1)].startPx + rows[static_cast<std::size_t>(r1)].lengthPx) - rows[static_cast<std::size_t>(r0)].startPx;
                    }
                    (void)layoutRec(childId, cellX, cellY, std::max(8.0f, cellW), std::max(8.0f, cellH), depth + 1);
                }
                return selfRes;
            }

            const bool isStack = (tag == "StackPanel" || tag == "WrapPanel");
            bool isHorizontal = (tag == "WrapPanel");
            float spacing = (tag == "WrapPanel") ? 4.0f : 0.0f;
            if (tag == "StackPanel") {
                if (const auto ori = dom.GetAttributeValue(elId, "Orientation")) {
                    isHorizontal = (ToLowerCopy(*ori) == "horizontal");
                }
                if (const auto sp = dom.GetAttributeValue(elId, "Spacing")) {
                    (void)TryParseFloat(*sp, spacing);
                }
            }

            float cursorX = innerX;
            float cursorY = innerY;
            for (const std::int32_t childId : el->children) {
                const LayoutResult childRes = layoutRec(childId, cursorX, cursorY, innerW, innerH, depth + 1);
                if (isStack && childRes.occupiesSpace) {
                    if (isHorizontal) {
                        cursorX = childRes.x + childRes.w + spacing;
                    } else {
                        cursorY = childRes.y + childRes.h + spacing;
                    }
                }
            }
            return selfRes;
        };

    (void)layoutRec(rootId, 0.0f, 0.0f, std::max(16.0f, canvasWidth), std::max(16.0f, canvasHeight), 0);
    return elementBounds_.size();
}

const DesignerElementBounds* XamlDesignerController::FindElementBounds(std::int32_t elementId) const noexcept {
    for (const auto& b : elementBounds_) {
        if (b.elementId == elementId) return &b;
    }
    return nullptr;
}

SelectionAdornerRect XamlDesignerController::BuildAdornerForBounds(
    const DesignerElementBounds& bounds,
    float handleSize) {
    SelectionAdornerRect adorner{};
    adorner.elementId = bounds.elementId;
    adorner.tagName = bounds.tagName;
    const auto r = bounds.canvas ? bounds.canvas->adornerBounds
        : aero::Rect{bounds.x, bounds.y, bounds.width, bounds.height};
    adorner.x = r.x;
    adorner.y = r.y;
    adorner.w = r.width;
    adorner.h = r.height;

    const float half = handleSize * 0.5f;
    const float cx = r.x + r.width * 0.5f;
    const float cy = r.y + r.height * 0.5f;
    const float rx = r.x + r.width;
    const float by = r.y + r.height;

    const float coords[8][2] = {
        {r.x, r.y}, // 0: Top-Left
        {cx,  r.y}, // 1: Top-Center
        {rx,  r.y}, // 2: Top-Right
        {r.x, cy}, // 3: Middle-Left
        {rx,  cy}, // 4: Middle-Right
        {r.x, by}, // 5: Bottom-Left
        {cx,  by}, // 6: Bottom-Center
        {rx,  by}, // 7: Bottom-Right
    };

    for (int i = 0; i < 8; ++i) {
        adorner.handles[static_cast<std::size_t>(i)] = DesignerHandleRect{
            bounds.canvas && bounds.canvas->scrollVisibleLayoutRect ? -1 : i,
            coords[i][0] - half,
            coords[i][1] - half,
            handleSize,
            handleSize};
    }
    return adorner;
}

bool XamlDesignerController::HitTestCanvasPoint(
    float localX,
    float localY,
    std::int32_t& outElementId,
    SelectionAdornerRect* outAdorner,
    bool directLeafOnly) const {
    outElementId = -1;
    const DesignerElementBounds* best = nullptr;
    const auto& dom = session_.Dom();

    for (const auto& b : elementBounds_) {
        if (b.width <= 0.5f || b.height <= 0.5f) continue;
        if (!IsElementHitTestableInDom(b.elementId)) continue;
        if (!CanvasPointHits(b, localX, localY)) continue;
        if (directLeafOnly) {
            if (const auto* el = dom.GetElement(b.elementId)) {
                bool hasVisualChildHit = false;
                for (const std::int32_t cid : el->children) {
                    if (!IsElementHitTestableInDom(cid)) continue;
                    if (const auto* cb = FindElementBounds(cid)) {
                        if (CanvasPointHits(*cb, localX, localY)) {
                            hasVisualChildHit = true;
                            break;
                        }
                    }
                }
                if (hasVisualChildHit) continue;
            }
        }
        if (!best) {
            best = &b;
            continue;
        }
        // Prefer innermost (deepest) element; on tie prefer higher Panel.ZIndex, then later paint order (elementId)
        if (b.depth > best->depth) {
            best = &b;
        } else if (b.depth == best->depth) {
            if (b.zOrder > best->zOrder ||
                (b.zOrder == best->zOrder && b.elementId > best->elementId)) {
                best = &b;
            }
        }
    }

    if (!best) {
        return false;
    }

    outElementId = best->elementId;
    if (outAdorner) {
        *outAdorner = BuildAdornerForBounds(*best);
    }
    return true;
}

std::optional<SelectionAdornerRect> XamlDesignerController::GetSelectionAdorner() const {
    if (selectedElementId_ < 0 || !IsElementEffectivelyVisible(selectedElementId_)) {
        return std::nullopt;
    }
    const DesignerElementBounds* b = FindElementBounds(selectedElementId_);
    if (!b || b->width <= 0.5f || b->height <= 0.5f) {
        return std::nullopt;
    }
    auto outline = BuildAdornerForBounds(*b);
    if (outline.w <= 0.5f || outline.h <= 0.5f) return std::nullopt;
    return outline;
}

int XamlDesignerController::HitTestAdornerHandle(float localX, float localY) const noexcept {
    if (selectedElementId_ < 0 || !IsElementEffectivelyVisible(selectedElementId_)) {
        return -1;
    }
    const DesignerElementBounds* b = FindElementBounds(selectedElementId_);
    if (!b || b->width <= 0.5f || b->height <= 0.5f) {
        return -1;
    }
    const SelectionAdornerRect adorner = BuildAdornerForBounds(*b);
    for (const auto& h : adorner.handles) {
        if (h.handleIndex < 0) continue;
        if (localX >= h.x && localX <= h.x + h.w && localY >= h.y && localY <= h.y + h.h) {
            return h.handleIndex;
        }
    }
    return -1;
}

void XamlDesignerController::ComputeAlignmentGuides(
    std::int32_t elementId,
    float x,
    float y,
    float w,
    float h,
    float canvasW,
    float canvasH,
    float threshold,
    float* outSnappedX,
    float* outSnappedY,
    bool checkLeft,
    bool checkRight,
    bool checkTop,
    bool checkBottom) {
    activeGuides_.clear();
    float snappedX = x;
    float snappedY = y;
    float bestDx = threshold + 0.001f;
    float bestDy = threshold + 0.001f;
    XamlAlignmentGuide bestGuideX{};
    XamlAlignmentGuide bestGuideY{};
    bool foundX = false;
    bool foundY = false;

    const float cX = x + w * 0.5f;
    const float rX = x + w;
    const float cY = y + h * 0.5f;
    const float bY = y + h;

    std::string selfTag;
    if (const auto* el = session_.Dom().GetElement(elementId)) {
        selfTag = el->localName.empty() ? el->rawName : el->localName;
    }
    const bool selfIsText = IsTextBearingControlTag(selfTag);
    const float selfBaselineY = y + h * 0.78f;

    auto considerX = [&](float targetPos, float startY, float endY, const char* kind, std::string lbl = {}) {
        const float anchors[3] = {x, cX, rX};
        const bool enabled[3] = {checkLeft, checkLeft && checkRight, checkRight};
        for (int ai = 0; ai < 3; ++ai) {
            if (!enabled[ai]) continue;
            const float diff = targetPos - anchors[ai];
            if (std::fabs(diff) < std::fabs(bestDx)) {
                bestDx = diff;
                snappedX = x + diff;
                bestGuideX = XamlAlignmentGuide{true, targetPos, startY, endY, kind, lbl};
                foundX = true;
            }
        }
    };
    auto considerY = [&](float targetPos, float startX, float endX, const char* kind, std::string lbl = {}) {
        const float anchors[3] = {y, cY, bY};
        const bool enabled[3] = {checkTop, checkTop && checkBottom, checkBottom};
        for (int ai = 0; ai < 3; ++ai) {
            if (!enabled[ai]) continue;
            const float diff = targetPos - anchors[ai];
            if (std::fabs(diff) < std::fabs(bestDy)) {
                bestDy = diff;
                snappedY = y + diff;
                bestGuideY = XamlAlignmentGuide{false, targetPos, startX, endX, kind, lbl};
                foundY = true;
            }
        }
    };

    if (canvasW > 1.0f) {
        considerX(canvasW * 0.5f, 0.0f, canvasH, "CanvasCenterX");
    }
    if (canvasH > 1.0f) {
        considerY(canvasH * 0.5f, 0.0f, canvasW, "CanvasCenterY");
    }

    std::vector<const DesignerElementBounds*> siblings;
    for (const auto& sb : elementBounds_) {
        if (sb.elementId == elementId || sb.elementId <= 0 || IsNonVisualXamlTag(sb.tagName)) continue;
        if (!IsElementEffectivelyVisible(sb.elementId)) continue;
        if (sb.elementId == session_.Dom().RootElementId()) continue;
        siblings.push_back(&sb);
        const float minY = std::min(y, sb.y);
        const float maxY = std::max(bY, sb.y + sb.height);
        const float minX = std::min(x, sb.x);
        const float maxX = std::max(rX, sb.x + sb.width);
        considerX(sb.x, minY, maxY, "SiblingEdgeX");
        considerX(sb.x + sb.width * 0.5f, minY, maxY, "SiblingCenterX");
        considerX(sb.x + sb.width, minY, maxY, "SiblingEdgeX");
        considerY(sb.y, minX, maxX, "SiblingEdgeY");
        considerY(sb.y + sb.height * 0.5f, minX, maxX, "SiblingCenterY");
        considerY(sb.y + sb.height, minX, maxX, "SiblingEdgeY");

        // Cyan Text Baseline Snapping (Section 2.4.2) — semantic priority on text-bearing controls
        if (selfIsText && IsTextBearingControlTag(sb.tagName) && checkTop && checkBottom) {
            const float sibBaseY = sb.y + sb.height * 0.78f;
            const float baseDiff = sibBaseY - selfBaselineY;
            if (std::fabs(baseDiff) <= std::fabs(bestDy)) {
                bestDy = baseDiff;
                snappedY = y + baseDiff;
                bestGuideY = XamlAlignmentGuide{false, sibBaseY, minX, maxX, "BaselineY", "Baseline"};
                foundY = true;
            }
        }
    }

    // Equal-Spacing Detection across >=2 siblings in the same horizontal band (Magenta "16px" gap badges)
    bool foundEqualX = false;
    if (siblings.size() >= 2u && checkLeft && checkRight) {
        std::vector<const DesignerElementBounds*> hRow;
        for (const auto* sb : siblings) {
            const float overlapBottom = std::min(y + h, sb->y + sb->height);
            const float overlapTop = std::max(y, sb->y);
            if (overlapBottom >= overlapTop - 64.0f) {
                hRow.push_back(sb);
            }
        }
        std::sort(hRow.begin(), hRow.end(), [](const auto* a, const auto* b) { return a->x < b->x; });
        for (std::size_t i = 0u; i + 1u < hRow.size(); ++i) {
            const float gapRef = hRow[i + 1u]->x - (hRow[i]->x + hRow[i]->width);
            if (gapRef < 2.0f || gapRef > 240.0f) continue;
            const float candRightX = hRow[i + 1u]->x + hRow[i + 1u]->width + gapRef;
            if (std::fabs(x - candRightX) <= threshold) {
                snappedX = candRightX;
                foundX = false;
                foundEqualX = true;
                const std::string gapLbl = FormatCompactNumber(std::round(gapRef)) + "px";
                const float midBandY = snappedY + h * 0.5f;
                activeGuides_.push_back(XamlAlignmentGuide{
                    false, midBandY, hRow[i]->x + hRow[i]->width, hRow[i + 1u]->x, "EqualSpacingX", gapLbl});
                activeGuides_.push_back(XamlAlignmentGuide{
                    false, midBandY, hRow[i + 1u]->x + hRow[i + 1u]->width, snappedX, "EqualSpacingX", gapLbl});
                break;
            }
        }
    }

    if (foundX && !foundEqualX) activeGuides_.push_back(bestGuideX);
    if (foundY) activeGuides_.push_back(bestGuideY);

    if (outSnappedX) *outSnappedX = snappedX;
    if (outSnappedY) *outSnappedY = snappedY;
}

bool XamlDesignerController::ResizeOrMoveSelectedElement(
    float dx,
    float dy,
    int handleIndex,
    std::string mergeKey,
    bool snapToGuides,
    float canvasWidth,
    float canvasHeight,
    bool altMoveCell) {
    if (selectedElementId_ < 0 || IsElementLocked(selectedElementId_) ||
        !IsElementEffectivelyVisible(selectedElementId_)) {
        return false;
    }
    const auto* el = session_.Dom().GetElement(selectedElementId_);
    if (!el) return false;

    const DesignerElementBounds* cachedBounds = FindElementBounds(selectedElementId_);
    if (!cachedBounds) {
        (void)ComputeFallbackVisualBounds(canvasWidth, canvasHeight);
        cachedBounds = FindElementBounds(selectedElementId_);
    }
    const std::string tag = el->localName.empty() ? el->rawName : el->localName;
    const std::string parentTag = GetParentContainerTag(selectedElementId_);
    const bool isCanvasParent = (parentTag == "Canvas");
    const bool isMoveOp = (handleIndex < 0 || handleIndex > 7);

    // Screen-space gestures arrive in canvas DIPs. Width/margin/Canvas.Left are parent
    // layout DIPs, which differ inside a Viewbox or a projected panel.
    if (cachedBounds && cachedBounds->canvas && el->parentId >= 0) {
        if (const auto* parent = FindElementBounds(el->parentId); parent && parent->canvas) {
            const auto& r = cachedBounds->canvas->bounds;
            const aero::Point center{r.x + 0.5f * r.width, r.y + 0.5f * r.height};
            aero::Point before{}, after{};
            const auto& map = parent->canvas->layoutToCanvas;
            if (!map.InverseProjectScreenToLocalPlane(center, before) ||
                !map.InverseProjectScreenToLocalPlane({center.x + dx, center.y + dy}, after)) {
                return false;
            }
            dx = after.x - before.x;
            dy = after.y - before.y;
        }
    }

    // Container-aware Grid Alt+Drag cross-cell reassignment
    if (isMoveOp && altMoveCell && parentTag == "Grid" && el->parentId >= 0) {
        const float targetX = (cachedBounds ? cachedBounds->x : 0.0f) + dx;
        const float targetY = (cachedBounds ? cachedBounds->y : 0.0f) + dy;
        return MoveElementToGridCell(selectedElementId_, targetX, targetY, canvasWidth, canvasHeight, std::move(mergeKey));
    }

    // Layout-constrained move guard: block free translation inside flow/dock panels (StackPanel/WrapPanel/DockPanel/UniformGrid) or root.
    if (isMoveOp && !CanFreelyMoveElement(selectedElementId_)) {
        return false;
    }

    float curW = cachedBounds && cachedBounds->width > 0.0f
        ? cachedBounds->width
        : DefaultControlWidth(tag);
    float curH = cachedBounds && cachedBounds->height > 0.0f
        ? cachedBounds->height
        : DefaultControlHeight(tag);
    if (const auto wAttr = session_.Dom().GetAttributeValue(selectedElementId_, "Width")) {
        (void)TryParseFloat(*wAttr, curW);
    }
    if (const auto hAttr = session_.Dom().GetAttributeValue(selectedElementId_, "Height")) {
        (void)TryParseFloat(*hAttr, curH);
    }

    ParsedThickness margin{};
    if (const auto mAttr = session_.Dom().GetAttributeValue(selectedElementId_, "Margin")) {
        margin = ParseThicknessAttr(*mAttr);
    }

    const DesignerElementBounds* parentBounds =
        (el->parentId >= 0) ? FindElementBounds(el->parentId) : nullptr;
    const float parentOriginX = parentBounds ? parentBounds->x : 0.0f;
    const float parentOriginY = parentBounds ? parentBounds->y : 0.0f;
    const float effectiveCanvasW = (isCanvasParent && parentBounds && parentBounds->width > 8.0f)
        ? parentBounds->width
        : canvasWidth;
    const float effectiveCanvasH = (isCanvasParent && parentBounds && parentBounds->height > 8.0f)
        ? parentBounds->height
        : canvasHeight;

    const bool callerProvidedMergeKey = !mergeKey.empty();
    const std::string effectiveMergeKey = callerProvidedMergeKey
        ? std::move(mergeKey)
        : ("XamlDesigner.Transform." + std::to_string(++transformOpSeq_));

    if (isMoveOp) {
        float baseWorldX = cachedBounds ? cachedBounds->x : (parentOriginX + margin.left);
        float baseWorldY = cachedBounds ? cachedBounds->y : (parentOriginY + margin.top);
        if (isCanvasParent) {
            float cl0 = cachedBounds ? std::max(0.0f, cachedBounds->x - parentOriginX) : 0.0f;
            float ct0 = cachedBounds ? std::max(0.0f, cachedBounds->y - parentOriginY) : 0.0f;
            if (const auto cl = session_.Dom().GetAttributeValue(selectedElementId_, "Canvas.Left")) {
                (void)TryParseFloat(*cl, cl0);
            }
            if (const auto ct = session_.Dom().GetAttributeValue(selectedElementId_, "Canvas.Top")) {
                (void)TryParseFloat(*ct, ct0);
            }
            baseWorldX = parentOriginX + cl0;
            baseWorldY = parentOriginY + ct0;
        }
        if (snapToGuides) {
            float snappedX = baseWorldX + dx;
            float snappedY = baseWorldY + dy;
            ComputeAlignmentGuides(
                selectedElementId_,
                baseWorldX + dx,
                baseWorldY + dy,
                curW,
                curH,
                canvasWidth,
                canvasHeight,
                6.0f,
                &snappedX,
                &snappedY);
            if (dx != 0.0f) dx = snappedX - baseWorldX;
            if (dy != 0.0f) dy = snappedY - baseWorldY;
        }

        // Collect all movable selected targets (deduplicating descendants when an ancestor is also selected)
        std::vector<std::int32_t> moveTargets;
        if (selectedElementIds_.size() > 1u && IsElementSelected(selectedElementId_)) {
            std::unordered_set<std::int32_t> movableSelSet;
            for (const std::int32_t sid : selectedElementIds_) {
                if (CanFreelyMoveElement(sid)) {
                    movableSelSet.insert(sid);
                }
            }
            for (const std::int32_t sid : selectedElementIds_) {
                if (movableSelSet.count(sid) == 0u) continue;
                bool ancSelected = false;
                const auto* sEl = session_.Dom().GetElement(sid);
                for (std::int32_t p = sEl ? sEl->parentId : -1, g = 0; p >= 0 && g < 128; ++g) {
                    if (movableSelSet.count(p) > 0u) {
                        ancSelected = true;
                        break;
                    }
                    const auto* pNode = session_.Dom().GetElement(p);
                    p = pNode ? pNode->parentId : -1;
                }
                if (!ancSelected) {
                    moveTargets.push_back(sid);
                }
            }
        }
        if (moveTargets.empty()) {
            moveTargets.push_back(selectedElementId_);
        }

        if (!callerProvidedMergeKey) {
            transactionBus_.BreakCoalesceChain();
        }

        aero::XamlDomDocument working = session_.Dom();
        bool patchedWorking = false;
        std::unordered_map<std::int32_t, std::pair<float, float>> appliedShifts;

        auto snapMoveScalar = [step = snapGridStep_](float v) noexcept -> float {
            if (step >= 1.0f) {
                return std::round(v / step) * step;
            }
            return v;
        };

        for (const std::int32_t tid : moveTargets) {
            const auto* tEl = working.GetElement(tid);
            if (!tEl || tEl->parentId < 0) continue;
            const auto* tpEl = working.GetElement(tEl->parentId);
            if (!tpEl) continue;
            const std::string tTag = tEl->localName.empty() ? tEl->rawName : tEl->localName;
            const std::string tpTag = tpEl->localName.empty() ? tpEl->rawName : tpEl->localName;
            const DesignerElementBounds* tb = FindElementBounds(tid);
            const DesignerElementBounds* tpb = FindElementBounds(tEl->parentId);

            float tW = (tb && tb->width > 0.0f) ? tb->width : DefaultControlWidth(tTag);
            float tH = (tb && tb->height > 0.0f) ? tb->height : DefaultControlHeight(tTag);
            bool hasExplicitW = false;
            bool hasExplicitH = false;
            if (const auto wa = working.GetAttributeValue(tid, "Width"); wa && TryParseFloat(*wa, tW)) {
                hasExplicitW = true;
            }
            if (const auto ha = working.GetAttributeValue(tid, "Height"); ha && TryParseFloat(*ha, tH)) {
                hasExplicitH = true;
            }

            if (tpTag == "Canvas") {
                const float tpOrigX = tpb ? tpb->x : 0.0f;
                const float tpOrigY = tpb ? tpb->y : 0.0f;
                const float tpW = (tpb && tpb->width > 8.0f) ? tpb->width : canvasWidth;
                const float tpH = (tpb && tpb->height > 8.0f) ? tpb->height : canvasHeight;
                float oldCL = tb ? std::max(0.0f, tb->x - tpOrigX) : 0.0f;
                float oldCT = tb ? std::max(0.0f, tb->y - tpOrigY) : 0.0f;
                if (const auto cl = working.GetAttributeValue(tid, "Canvas.Left")) (void)TryParseFloat(*cl, oldCL);
                if (const auto ct = working.GetAttributeValue(tid, "Canvas.Top")) (void)TryParseFloat(*ct, oldCT);
                float nextCL = std::max(0.0f, oldCL + dx);
                float nextCT = std::max(0.0f, oldCT + dy);
                if (tpW > 0.0f) nextCL = std::min(nextCL, std::max(0.0f, tpW - tW));
                if (tpH > 0.0f) nextCT = std::min(nextCT, std::max(0.0f, tpH - tH));
                nextCL = std::max(0.0f, snapMoveScalar(nextCL));
                nextCT = std::max(0.0f, snapMoveScalar(nextCT));
                const bool moveX = dx != 0.0f && !HasAuthoredExpression(working, tid, "Canvas.Left") &&
                    (working.FindAttribute(tid, "Canvas.Left") ||
                     (!working.FindAttribute(tid, "Canvas.Right") && !HasAuthoredExpression(working, tid, "Canvas.Right")));
                const bool moveY = dy != 0.0f && !HasAuthoredExpression(working, tid, "Canvas.Top") &&
                    (working.FindAttribute(tid, "Canvas.Top") ||
                     (!working.FindAttribute(tid, "Canvas.Bottom") && !HasAuthoredExpression(working, tid, "Canvas.Bottom")));
                if (moveX) patchedWorking = working.SetAttributeInPlace(tid, "Canvas.Left", FormatCompactNumber(nextCL), nullptr) || patchedWorking;
                if (moveY) patchedWorking = working.SetAttributeInPlace(tid, "Canvas.Top", FormatCompactNumber(nextCT), nullptr) || patchedWorking;
                appliedShifts[tid] = {moveX ? nextCL - oldCL : 0.0f, moveY ? nextCT - oldCT : 0.0f};
                continue;
            }

            // Anchor-aware Margin translation inside Grid / Border / Window / UserControl / ContentControl
            if (HasAuthoredExpression(working, tid, "Margin")) continue;
            const bool moveX = dx != 0.0f && !HasAuthoredExpression(working, tid, "HorizontalAlignment");
            const bool moveY = dy != 0.0f && !HasAuthoredExpression(working, tid, "VerticalAlignment");
            if (!moveX && !moveY) continue;
            ParsedThickness pPad{};
            if (const auto pa = working.GetAttributeValue(tEl->parentId, "Padding")) {
                pPad = ParseThicknessAttr(*pa);
            }
            float refX = (tpb ? tpb->x : 0.0f) + pPad.left;
            float refY = (tpb ? tpb->y : 0.0f) + pPad.top;
            float refW = std::max(8.0f, ((tpb && tpb->width > 8.0f) ? tpb->width : canvasWidth) - pPad.left - pPad.right);
            float refH = std::max(8.0f, ((tpb && tpb->height > 8.0f) ? tpb->height : canvasHeight) - pPad.top - pPad.bottom);

            if (tpTag == "Grid") {
                const auto tracks = InspectGridTracks(tEl->parentId, canvasWidth, canvasHeight);
                std::vector<XamlGridTrackInfo> cols;
                std::vector<XamlGridTrackInfo> rows;
                for (const auto& tr : tracks) {
                    if (tr.isColumn) cols.push_back(tr);
                    else rows.push_back(tr);
                }
                int rIdx = 0, cIdx = 0, rSpan = 1, cSpan = 1;
                float tmp = 0.0f;
                if (const auto gr = working.GetAttributeValue(tid, "Grid.Row"); gr && TryParseFloat(*gr, tmp)) rIdx = std::max(0, static_cast<int>(tmp));
                if (const auto gc = working.GetAttributeValue(tid, "Grid.Column"); gc && TryParseFloat(*gc, tmp)) cIdx = std::max(0, static_cast<int>(tmp));
                if (const auto grs = working.GetAttributeValue(tid, "Grid.RowSpan"); grs && TryParseFloat(*grs, tmp)) rSpan = std::max(1, static_cast<int>(tmp));
                if (const auto gcs = working.GetAttributeValue(tid, "Grid.ColumnSpan"); gcs && TryParseFloat(*gcs, tmp)) cSpan = std::max(1, static_cast<int>(tmp));
                const float gx = tpb ? tpb->x : 0.0f;
                const float gy = tpb ? tpb->y : 0.0f;
                if (!cols.empty()) {
                    const int c0 = std::min(cIdx, static_cast<int>(cols.size()) - 1);
                    const int c1 = std::min(c0 + cSpan - 1, static_cast<int>(cols.size()) - 1);
                    refX = gx + cols[static_cast<std::size_t>(c0)].startPx;
                    refW = std::max(8.0f, (cols[static_cast<std::size_t>(c1)].startPx + cols[static_cast<std::size_t>(c1)].lengthPx) - cols[static_cast<std::size_t>(c0)].startPx);
                }
                if (!rows.empty()) {
                    const int r0 = std::min(rIdx, static_cast<int>(rows.size()) - 1);
                    const int r1 = std::min(r0 + rSpan - 1, static_cast<int>(rows.size()) - 1);
                    refY = gy + rows[static_cast<std::size_t>(r0)].startPx;
                    refH = std::max(8.0f, (rows[static_cast<std::size_t>(r1)].startPx + rows[static_cast<std::size_t>(r1)].lengthPx) - rows[static_cast<std::size_t>(r0)].startPx);
                }
            }

            ParsedThickness oldM{};
            if (const auto ma = working.GetAttributeValue(tid, "Margin")) {
                oldM = ParseThicknessAttr(*ma);
            }
            ParsedThickness nextM = oldM;
            float shiftX = 0.0f;
            float shiftY = 0.0f;

            const auto haAttr = working.GetAttributeValue(tid, "HorizontalAlignment");
            const bool hasExplicitHa = haAttr.has_value();
            const std::string ha = hasExplicitHa ? ToLowerCopy(TrimSv(*haAttr)) : std::string{};
            if (!moveX) {
                // Leave margin components and alignment untouched on this axis.
            } else if (!hasExplicitHa && (hasExplicitW || (!IsMultiChildPanelTag(tTag) && tTag != "Border"))) {
                const float curDistL = tb ? std::max(0.0f, tb->x - refX) : oldM.left;
                nextM.left = std::max(0.0f, snapMoveScalar(curDistL + dx));
                nextM.right = 0.0f;
                patchedWorking = working.SetAttributeInPlace(tid, "HorizontalAlignment", "Left", nullptr) || patchedWorking;
                shiftX = (refX + nextM.left) - (tb ? tb->x : (refX + oldM.left));
            } else if (ha == "left") {
                const float curDistL = tb ? std::max(0.0f, tb->x - refX) : oldM.left;
                nextM.left = std::max(0.0f, snapMoveScalar(curDistL + dx));
                shiftX = nextM.left - curDistL;
            } else if (ha == "right") {
                const float curDistR = tb ? std::max(0.0f, (refX + refW) - (tb->x + tW)) : oldM.right;
                nextM.right = std::max(0.0f, snapMoveScalar(curDistR - dx));
                shiftX = curDistR - nextM.right;
            } else if (ha == "center" || (ha == "stretch" && hasExplicitW && tW < refW - oldM.left - oldM.right)) {
                const float curNet = (oldM.left - oldM.right) * 0.5f;
                const float nextNet = snapMoveScalar(curNet + dx);
                nextM.left = nextNet >= 0.0f ? nextNet * 2.0f : 0.0f;
                nextM.right = nextNet < 0.0f ? -nextNet * 2.0f : 0.0f;
                shiftX = nextNet - curNet;
            } else {
                nextM.left = std::max(0.0f, snapMoveScalar(oldM.left + dx));
                nextM.right = std::max(0.0f, snapMoveScalar(oldM.right - dx));
                shiftX = nextM.left - oldM.left;
            }

            const auto vaAttr = working.GetAttributeValue(tid, "VerticalAlignment");
            const bool hasExplicitVa = vaAttr.has_value();
            const std::string va = hasExplicitVa ? ToLowerCopy(TrimSv(*vaAttr)) : std::string{};
            if (!moveY) {
                // Leave margin components and alignment untouched on this axis.
            } else if (!hasExplicitVa && (hasExplicitH || (!IsMultiChildPanelTag(tTag) && tTag != "Border"))) {
                const float curDistT = tb ? std::max(0.0f, tb->y - refY) : oldM.top;
                nextM.top = std::max(0.0f, snapMoveScalar(curDistT + dy));
                nextM.bottom = 0.0f;
                patchedWorking = working.SetAttributeInPlace(tid, "VerticalAlignment", "Top", nullptr) || patchedWorking;
                shiftY = (refY + nextM.top) - (tb ? tb->y : (refY + oldM.top));
            } else if (va == "top") {
                const float curDistT = tb ? std::max(0.0f, tb->y - refY) : oldM.top;
                nextM.top = std::max(0.0f, snapMoveScalar(curDistT + dy));
                shiftY = nextM.top - curDistT;
            } else if (va == "bottom") {
                const float curDistB = tb ? std::max(0.0f, (refY + refH) - (tb->y + tH)) : oldM.bottom;
                nextM.bottom = std::max(0.0f, snapMoveScalar(curDistB - dy));
                shiftY = curDistB - nextM.bottom;
            } else if (va == "center" || (va == "stretch" && hasExplicitH && tH < refH - oldM.top - oldM.bottom)) {
                const float curNetY = (oldM.top - oldM.bottom) * 0.5f;
                const float nextNetY = snapMoveScalar(curNetY + dy);
                nextM.top = nextNetY >= 0.0f ? nextNetY * 2.0f : 0.0f;
                nextM.bottom = nextNetY < 0.0f ? -nextNetY * 2.0f : 0.0f;
                shiftY = nextNetY - curNetY;
            } else {
                nextM.top = std::max(0.0f, snapMoveScalar(oldM.top + dy));
                nextM.bottom = std::max(0.0f, snapMoveScalar(oldM.bottom - dy));
                shiftY = nextM.top - oldM.top;
            }

            patchedWorking = working.SetAttributeInPlace(tid, "Margin", FormatThickness(nextM), nullptr) || patchedWorking;
            appliedShifts[tid] = {shiftX, shiftY};
        }

        bool anyMoveApplied = false;
        if (patchedWorking && working.SourceText() != session_.SourceText()) {
            anyMoveApplied = session_.ApplySourcePatchFromDesigner(
                working.SourceText(),
                moveTargets.size() > 1u ? "Move XAML Elements" : "Move XAML Element",
                effectiveMergeKey);
        }
        if (!callerProvidedMergeKey) {
            transactionBus_.BreakCoalesceChain();
        }
        if (anyMoveApplied && !appliedShifts.empty()) {
            const auto& updatedDom = session_.Dom();
            for (auto& b : elementBounds_) {
                for (std::int32_t cur = b.elementId, g = 0; cur >= 0 && g < 128; ++g) {
                    if (const auto sIt = appliedShifts.find(cur); sIt != appliedShifts.end()) {
                        b.x += sIt->second.first;
                        b.y += sIt->second.second;
                        break;
                    }
                    const auto* ce = updatedDom.GetElement(cur);
                    cur = ce ? ce->parentId : -1;
                }
            }
        }
        return anyMoveApplied;
    }

    bool patchWidth = false;
    bool patchHeight = false;
    bool patchLeft = false;
    bool patchTop = false;

    float newW = curW;
    float newH = curH;
    float newCanvasLeft = cachedBounds ? std::max(0.0f, cachedBounds->x - parentOriginX) : 0.0f;
    float newCanvasTop = cachedBounds ? std::max(0.0f, cachedBounds->y - parentOriginY) : 0.0f;
    if (isCanvasParent) {
        if (const auto cl = session_.Dom().GetAttributeValue(selectedElementId_, "Canvas.Left")) {
            (void)TryParseFloat(*cl, newCanvasLeft);
        }
        if (const auto ct = session_.Dom().GetAttributeValue(selectedElementId_, "Canvas.Top")) {
            (void)TryParseFloat(*ct, newCanvasTop);
        }
    }
    const float oldCanvasLeft = newCanvasLeft;
    const float oldCanvasTop = newCanvasTop;

    constexpr float kMinDim = 8.0f;
    {
        const auto& dom = session_.Dom();
        const auto id = selectedElementId_;
        const bool horizontal = dx != 0.0f && !HasAuthoredExpression(dom, id, "Width");
        const bool vertical = dy != 0.0f && !HasAuthoredExpression(dom, id, "Height");
        const bool leftEditable = !isCanvasParent || (!HasAuthoredExpression(dom, id, "Canvas.Left") &&
            (dom.FindAttribute(id, "Canvas.Left") ||
             (!dom.FindAttribute(id, "Canvas.Right") && !HasAuthoredExpression(dom, id, "Canvas.Right"))));
        const bool topEditable = !isCanvasParent || (!HasAuthoredExpression(dom, id, "Canvas.Top") &&
            (dom.FindAttribute(id, "Canvas.Top") ||
             (!dom.FindAttribute(id, "Canvas.Bottom") && !HasAuthoredExpression(dom, id, "Canvas.Bottom"))));
        const bool affectsLeft = horizontal && leftEditable && (handleIndex == 0 || handleIndex == 3 || handleIndex == 5);
        const bool affectsRight = horizontal && (handleIndex == 2 || handleIndex == 4 || handleIndex == 7);
        const bool affectsTop = vertical && topEditable && (handleIndex == 0 || handleIndex == 1 || handleIndex == 2);
        const bool affectsBottom = vertical && (handleIndex == 5 || handleIndex == 6 || handleIndex == 7);

        if (snapToGuides) {
            const float baseX = isCanvasParent ? (parentOriginX + newCanvasLeft) : (cachedBounds ? cachedBounds->x : margin.left);
            const float baseY = isCanvasParent ? (parentOriginY + newCanvasTop) : (cachedBounds ? cachedBounds->y : margin.top);
            const float candX = (affectsLeft && isCanvasParent) ? (baseX + dx) : baseX;
            const float candY = (affectsTop && isCanvasParent) ? (baseY + dy) : baseY;
            const float candW = affectsRight ? std::max(kMinDim, curW + dx) : (affectsLeft ? std::max(kMinDim, curW - dx) : curW);
            const float candH = affectsBottom ? std::max(kMinDim, curH + dy) : (affectsTop ? std::max(kMinDim, curH - dy) : curH);
            float snappedX = candX;
            float snappedY = candY;
            ComputeAlignmentGuides(
                selectedElementId_,
                candX,
                candY,
                candW,
                candH,
                canvasWidth,
                canvasHeight,
                6.0f,
                &snappedX,
                &snappedY,
                affectsLeft && isCanvasParent,
                affectsRight,
                affectsTop && isCanvasParent,
                affectsBottom);
            if ((affectsLeft && isCanvasParent) || affectsRight) dx += (snappedX - candX);
            if ((affectsTop && isCanvasParent) || affectsBottom) dy += (snappedY - candY);
        }

        if (affectsRight) {
            newW = std::max(kMinDim, curW + dx);
            if (effectiveCanvasW > 0.0f) {
                const float baseX = std::max(0.0f, isCanvasParent ? newCanvasLeft : 0.0f);
                newW = std::min(newW, std::max(kMinDim, effectiveCanvasW - baseX));
            }
            patchWidth = true;
        } else if (affectsLeft) {
            if (isCanvasParent) {
                const float origLeft = std::max(0.0f, oldCanvasLeft);
                const float origRight = origLeft + curW;
                const float clampedLeft = (effectiveCanvasW > 0.0f)
                    ? std::max(0.0f, std::min(origLeft + dx, std::max(0.0f, origRight - kMinDim)))
                    : (origLeft + dx);
                newW = (effectiveCanvasW > 0.0f) ? std::max(kMinDim, origRight - clampedLeft) : std::max(kMinDim, curW - dx);
                const float actualDx = curW - newW;
                newCanvasLeft = (effectiveCanvasW > 0.0f) ? clampedLeft : std::max(0.0f, newCanvasLeft + actualDx);
                patchLeft = true;
            } else {
                // In layout containers, resizing changes Width without corrupting Margin
                newW = std::max(kMinDim, curW - dx);
                if (effectiveCanvasW > 0.0f) {
                    newW = std::min(newW, effectiveCanvasW);
                }
            }
            patchWidth = true;
        }

        if (affectsBottom) {
            newH = std::max(kMinDim, curH + dy);
            if (effectiveCanvasH > 0.0f) {
                const float baseY = std::max(0.0f, isCanvasParent ? newCanvasTop : 0.0f);
                newH = std::min(newH, std::max(kMinDim, effectiveCanvasH - baseY));
            }
            patchHeight = true;
        } else if (affectsTop) {
            if (isCanvasParent) {
                const float origTop = std::max(0.0f, oldCanvasTop);
                const float origBottom = origTop + curH;
                const float clampedTop = (effectiveCanvasH > 0.0f)
                    ? std::max(0.0f, std::min(origTop + dy, std::max(0.0f, origBottom - kMinDim)))
                    : (origTop + dy);
                newH = (effectiveCanvasH > 0.0f) ? std::max(kMinDim, origBottom - clampedTop) : std::max(kMinDim, curH - dy);
                const float actualDy = curH - newH;
                newCanvasTop = (effectiveCanvasH > 0.0f) ? clampedTop : std::max(0.0f, newCanvasTop + actualDy);
                patchTop = true;
            } else {
                // In layout containers, resizing changes Height without corrupting Margin
                newH = std::max(kMinDim, curH - dy);
                if (effectiveCanvasH > 0.0f) {
                    newH = std::min(newH, effectiveCanvasH);
                }
            }
            patchHeight = true;
        }
    }

    if (snapGridStep_ >= 1.0f) {
        auto snapScalar = [step = snapGridStep_](float v) noexcept -> float {
            return std::round(v / step) * step;
        };
        if (patchWidth) newW = std::max(kMinDim, snapScalar(newW));
        if (patchHeight) newH = std::max(kMinDim, snapScalar(newH));
        if (patchLeft) newCanvasLeft = std::max(0.0f, snapScalar(newCanvasLeft));
        if (patchTop) newCanvasTop = std::max(0.0f, snapScalar(newCanvasTop));
    }

    if (!callerProvidedMergeKey) {
        transactionBus_.BreakCoalesceChain();
    }

    bool anyApplied = false;
    aero::XamlDomDocument working = session_.Dom();
    bool patchedWorking = false;
    if (patchWidth) {
        patchedWorking = working.SetAttributeInPlace(selectedElementId_, "Width", FormatCompactNumber(newW), nullptr) || patchedWorking;
    }
    if (patchHeight) {
        patchedWorking = working.SetAttributeInPlace(selectedElementId_, "Height", FormatCompactNumber(newH), nullptr) || patchedWorking;
    }
    if (patchLeft) {
        patchedWorking = working.SetAttributeInPlace(selectedElementId_, "Canvas.Left", FormatCompactNumber(newCanvasLeft), nullptr) || patchedWorking;
    }
    if (patchTop) {
        patchedWorking = working.SetAttributeInPlace(selectedElementId_, "Canvas.Top", FormatCompactNumber(newCanvasTop), nullptr) || patchedWorking;
    }
    if (patchedWorking && working.SourceText() != session_.SourceText()) {
        anyApplied = session_.ApplySourcePatchFromDesigner(
            working.SourceText(),
            isMoveOp ? "Move XAML Element" : "Resize XAML Element",
            effectiveMergeKey);
    }

    if (!callerProvidedMergeKey) {
        transactionBus_.BreakCoalesceChain();
    }

    // Keep cached element bounds synced for immediate subsequent interactions
    if (anyApplied) {
        for (auto& b : elementBounds_) {
            if (b.elementId != selectedElementId_) continue;
            if (patchWidth) b.width = newW;
            if (patchHeight) b.height = newH;
            if (patchLeft) b.x += (newCanvasLeft - oldCanvasLeft);
            if (patchTop) b.y += (newCanvasTop - oldCanvasTop);
            break;
        }
    }

    return anyApplied;
}

std::int32_t XamlDesignerController::FindActiveGridContainerId(float canvasW, float canvasH) const noexcept {
    (void)canvasW;
    (void)canvasH;
    const auto& dom = session_.Dom();
    std::int32_t cur = selectedElementId_ >= 0 ? selectedElementId_ : dom.RootElementId();
    for (int depth = 0; depth < 32 && cur >= 0; ++depth) {
        const auto* el = dom.GetElement(cur);
        if (!el) break;
        const std::string tag = el->localName.empty() ? el->rawName : el->localName;
        if (tag == "Grid") return cur;
        cur = el->parentId;
    }
    for (const auto& el : dom.Elements()) {
        const std::string tag = el.localName.empty() ? el.rawName : el.localName;
        if (tag == "Grid") return el.id;
    }
    return -1;
}

std::vector<XamlGridTrackInfo> XamlDesignerController::InspectGridTracks(
    std::int32_t gridElementId,
    float canvasW,
    float canvasH) const {
    std::vector<XamlGridTrackInfo> result;
    const auto& dom = session_.Dom();
    const auto* gridEl = dom.GetElement(gridElementId);
    if (!gridEl) return result;
    const std::string gTag = gridEl->localName.empty() ? gridEl->rawName : gridEl->localName;
    if (gTag != "Grid") return result;

    float totalW = canvasW > 16.0f ? canvasW : 800.0f;
    float totalH = canvasH > 16.0f ? canvasH : 600.0f;
    if (const DesignerElementBounds* gb = FindElementBounds(gridElementId)) {
        if (gb->width > 8.0f) totalW = gb->width;
        if (gb->height > 8.0f) totalH = gb->height;
    } else {
        if (const auto wAttr = dom.GetAttributeValue(gridElementId, "Width")) {
            (void)TryParseFloat(*wAttr, totalW);
        }
        if (const auto hAttr = dom.GetAttributeValue(gridElementId, "Height")) {
            (void)TryParseFloat(*hAttr, totalH);
        }
    }

    auto resolveAxis = [&](bool isCol, float axisLen) {
        const std::string propSuffix = isCol ? ".ColumnDefinitions" : ".RowDefinitions";
        const std::string defTag = isCol ? "ColumnDefinition" : "RowDefinition";
        const std::string sizeAttr = isCol ? "Width" : "Height";

        struct RawTrack {
            std::int32_t defId = -1;
            std::string spec = "1*";
            bool isAuto = false;
            bool isStar = true;
            float val = 1.0f;
        };
        std::vector<RawTrack> raws;
        for (const std::int32_t cid : gridEl->children) {
            const auto* ch = dom.GetElement(cid);
            if (!ch) continue;
            const std::string cName = ch->rawName;
            if (cName.size() >= propSuffix.size() &&
                cName.compare(cName.size() - propSuffix.size(), propSuffix.size(), propSuffix) == 0) {
                for (const std::int32_t did : ch->children) {
                    const auto* defEl = dom.GetElement(did);
                    if (!defEl) continue;
                    const std::string dTag = defEl->localName.empty() ? defEl->rawName : defEl->localName;
                    if (dTag != defTag) continue;
                    RawTrack rt{};
                    rt.defId = did;
                    if (const auto sv = dom.GetAttributeValue(did, sizeAttr); sv.has_value() && !sv->empty()) {
                        rt.spec = std::string(TrimSv(*sv));
                    }
                    const std::string low = ToLowerCopy(rt.spec);
                    if (low == "auto") {
                        rt.isAuto = true;
                        rt.isStar = false;
                        rt.val = isCol ? 110.0f : 36.0f;
                    } else if (!rt.spec.empty() && rt.spec.back() == '*') {
                        rt.isStar = true;
                        const std::string prefix = rt.spec.substr(0u, rt.spec.size() - 1u);
                        float wv = 1.0f;
                        if (!prefix.empty() && TryParseFloat(prefix, wv) && wv > 0.01f) {
                            rt.val = wv;
                        } else {
                            rt.val = 1.0f;
                        }
                    } else {
                        float px = 120.0f;
                        if (TryParseFloat(rt.spec, px)) {
                            rt.isStar = false;
                            rt.val = std::max(8.0f, px);
                        }
                    }
                    raws.push_back(std::move(rt));
                }
            }
        }

        if (raws.empty()) {
            result.push_back(XamlGridTrackInfo{isCol, 0, -1, "1*", 0.0f, axisLen});
            return;
        }

        float fixedSum = 0.0f;
        float starSum = 0.0f;
        for (const auto& r : raws) {
            if (r.isStar) starSum += r.val;
            else fixedSum += r.val;
        }
        const float rem = std::max(0.0f, axisLen - fixedSum);
        float cursor = 0.0f;
        for (std::size_t i = 0u; i < raws.size(); ++i) {
            float len = raws[i].isStar
                ? (starSum > 0.001f ? (rem * (raws[i].val / starSum)) : 0.0f)
                : raws[i].val;
            len = std::max(4.0f, len);
            result.push_back(XamlGridTrackInfo{
                isCol,
                static_cast<int>(i),
                raws[i].defId,
                raws[i].spec,
                cursor,
                len});
            cursor += len;
        }
    };

    resolveAxis(true, totalW);
    resolveAxis(false, totalH);
    return result;
}

bool XamlDesignerController::SplitGridTrackAt(
    std::int32_t gridElementId,
    bool isColumn,
    float localOffsetPx,
    float canvasW,
    float canvasH) {
    const auto& dom = session_.Dom();
    const auto* gridEl = dom.GetElement(gridElementId);
    if (!gridEl) return false;
    const std::string gTag = gridEl->localName.empty() ? gridEl->rawName : gridEl->localName;
    if (gTag != "Grid") return false;

    const auto tracks = InspectGridTracks(gridElementId, canvasW, canvasH);
    const std::string propTag = isColumn ? "Grid.ColumnDefinitions" : "Grid.RowDefinitions";
    const std::string defTag = isColumn ? "ColumnDefinition" : "RowDefinition";
    const std::string sizeAttr = isColumn ? "Width" : "Height";

    std::int32_t defsContainerId = -1;
    for (const std::int32_t cid : gridEl->children) {
        if (const auto* ch = dom.GetElement(cid)) {
            if (ch->rawName == propTag) {
                defsContainerId = cid;
                break;
            }
        }
    }

    if (defsContainerId < 0) {
        float totalLen = isColumn ? canvasW : canvasH;
        if (const auto* gb = FindElementBounds(gridElementId)) {
            totalLen = isColumn ? gb->width : gb->height;
        }
        const float clamped = std::clamp(std::round(localOffsetPx), 24.0f, std::max(32.0f, totalLen - 24.0f));
        const std::string block =
            "<" + propTag + ">\n"
            "        <" + defTag + " " + sizeAttr + "=\"" + FormatCompactNumber(clamped) + "\"/>\n"
            "        <" + defTag + " " + sizeAttr + "=\"1*\"/>\n"
            "    </" + propTag + ">";
        return session_.InsertChildAtIndexFromDesigner(gridElementId, 0u, block);
    }

    int targetIndex = 0;
    const XamlGridTrackInfo* hitTrack = nullptr;
    for (const auto& tr : tracks) {
        if (tr.isColumn != isColumn) continue;
        if (localOffsetPx >= tr.startPx && localOffsetPx <= tr.startPx + tr.lengthPx) {
            hitTrack = &tr;
            targetIndex = tr.index;
            break;
        }
    }

    if (hitTrack && hitTrack->defElementId >= 0) {
        const float firstHalf = std::max(16.0f, std::round(localOffsetPx - hitTrack->startPx));
        const float secondHalf = std::max(16.0f, std::round(hitTrack->lengthPx - firstHalf));
        aero::XamlDomDocument working = dom;
        if (!hitTrack->rawSpec.empty() && hitTrack->rawSpec.back() != '*' && ToLowerCopy(hitTrack->rawSpec) != "auto") {
            (void)working.SetAttributeInPlace(hitTrack->defElementId, sizeAttr, FormatCompactNumber(firstHalf), nullptr);
            const std::string newDef = "<" + defTag + " " + sizeAttr + "=\"" + FormatCompactNumber(secondHalf) + "\"/>";
            if (!xaml_ops::InsertChildAtIndexInPlace(working, defsContainerId, static_cast<std::size_t>(targetIndex + 1), newDef, 4u, nullptr)) {
                return false;
            }
        } else {
            const std::string newDef = "<" + defTag + " " + sizeAttr + "=\"1*\"/>";
            if (!xaml_ops::InsertChildAtIndexInPlace(working, defsContainerId, static_cast<std::size_t>(targetIndex + 1), newDef, 4u, nullptr)) {
                return false;
            }
        }
        return session_.ApplySourcePatchFromDesigner(working.SourceText(), "Split Grid Track");
    }

    const std::string fallbackDef = "<" + defTag + " " + sizeAttr + "=\"1*\"/>";
    return session_.InsertChildControlFromPalette(defsContainerId, fallbackDef);
}

bool XamlDesignerController::CycleGridTrackMode(
    std::int32_t gridElementId,
    bool isColumn,
    int trackIndex,
    float canvasW,
    float canvasH) {
    const auto tracks = InspectGridTracks(gridElementId, canvasW, canvasH);
    const std::string sizeAttr = isColumn ? "Width" : "Height";
    for (const auto& tr : tracks) {
        if (tr.isColumn != isColumn || tr.index != trackIndex) continue;
        if (tr.defElementId < 0) {
            const std::string propTag = isColumn ? "Grid.ColumnDefinitions" : "Grid.RowDefinitions";
            const std::string defTag = isColumn ? "ColumnDefinition" : "RowDefinition";
            const float px = std::max(40.0f, std::round(tr.lengthPx));
            const std::string block =
                "<" + propTag + ">\n"
                "        <" + defTag + " " + sizeAttr + "=\"" + FormatCompactNumber(px) + "\"/>\n"
                "    </" + propTag + ">";
            return session_.InsertChildAtIndexFromDesigner(gridElementId, 0u, block);
        }
        const std::string low = ToLowerCopy(tr.rawSpec);
        std::string nextSpec = "1*";
        if (!tr.rawSpec.empty() && tr.rawSpec.back() == '*') {
            nextSpec = FormatCompactNumber(std::max(32.0f, std::round(tr.lengthPx)));
        } else if (low != "auto") {
            nextSpec = "Auto";
        } else {
            nextSpec = "1*";
        }
        return session_.SetAttributeFromDesigner(tr.defElementId, sizeAttr, nextSpec);
    }
    return false;
}

std::optional<XamlMarginAnchorState> XamlDesignerController::GetMarginAnchorState(
    std::int32_t elementId,
    float canvasW,
    float canvasH) const {
    const auto& dom = session_.Dom();
    const auto* el = dom.GetElement(elementId);
    if (!el || el->parentId < 0) return std::nullopt;
    const DesignerElementBounds* b = FindElementBounds(elementId);
    if (!b) return std::nullopt;

    float refX = 0.0f, refY = 0.0f;
    float refW = canvasW > 16.0f ? canvasW : 800.0f;
    float refH = canvasH > 16.0f ? canvasH : 600.0f;
    if (const auto* pb = FindElementBounds(el->parentId)) {
        refX = pb->x;
        refY = pb->y;
        refW = pb->width;
        refH = pb->height;
        if (const auto* pEl = dom.GetElement(el->parentId)) {
            const std::string pTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
            if (pTag == "Grid") {
                const auto tracks = InspectGridTracks(el->parentId, canvasW, canvasH);
                int rIdx = 0, cIdx = 0;
                float tmp = 0.0f;
                if (const auto gr = dom.GetAttributeValue(elementId, "Grid.Row"); gr && TryParseFloat(*gr, tmp)) rIdx = std::max(0, static_cast<int>(tmp));
                if (const auto gc = dom.GetAttributeValue(elementId, "Grid.Column"); gc && TryParseFloat(*gc, tmp)) cIdx = std::max(0, static_cast<int>(tmp));
                for (const auto& tr : tracks) {
                    if (tr.isColumn && tr.index == cIdx) { refX = pb->x + tr.startPx; refW = tr.lengthPx; }
                    if (!tr.isColumn && tr.index == rIdx) { refY = pb->y + tr.startPx; refH = tr.lengthPx; }
                }
            }
        }
    }

    std::string hAlign = "stretch";
    if (const auto ha = dom.GetAttributeValue(elementId, "HorizontalAlignment")) hAlign = ToLowerCopy(TrimSv(*ha));
    else hAlign = "left";

    std::string vAlign = "stretch";
    if (const auto va = dom.GetAttributeValue(elementId, "VerticalAlignment")) vAlign = ToLowerCopy(TrimSv(*va));
    else vAlign = "top";

    XamlMarginAnchorState st{};
    st.refX = refX;
    st.refY = refY;
    st.refW = refW;
    st.refH = refH;
    st.distLeft = std::max(0.0f, b->x - refX);
    st.distTop = std::max(0.0f, b->y - refY);
    st.distRight = std::max(0.0f, (refX + refW) - (b->x + b->width));
    st.distBottom = std::max(0.0f, (refY + refH) - (b->y + b->height));
    st.leftLocked = (hAlign == "left" || hAlign == "stretch");
    st.rightLocked = (hAlign == "right" || hAlign == "stretch");
    st.topLocked = (vAlign == "top" || vAlign == "stretch");
    st.bottomLocked = (vAlign == "bottom" || vAlign == "stretch");
    return st;
}

bool XamlDesignerController::ToggleMarginAnchorChain(
    std::int32_t elementId,
    int edgeIndex,
    float canvasW,
    float canvasH) {
    if (edgeIndex < 0 || edgeIndex > 3 || IsElementLocked(elementId)) return false;
    const auto stOpt = GetMarginAnchorState(elementId, canvasW, canvasH);
    const DesignerElementBounds* b = FindElementBounds(elementId);
    if (!stOpt.has_value() || !b) return false;

    XamlMarginAnchorState st = *stOpt;
    if (edgeIndex == 0) st.leftLocked = !st.leftLocked;
    else if (edgeIndex == 1) st.topLocked = !st.topLocked;
    else if (edgeIndex == 2) st.rightLocked = !st.rightLocked;
    else if (edgeIndex == 3) st.bottomLocked = !st.bottomLocked;

    aero::XamlDomDocument working = session_.Dom();
    ParsedThickness m{};
    if (const auto mAttr = working.GetAttributeValue(elementId, "Margin")) {
        m = ParseThicknessAttr(*mAttr);
    }

    if (edgeIndex == 0 || edgeIndex == 2) {
        if (st.leftLocked && st.rightLocked) {
            m.left = std::round(st.distLeft);
            m.right = std::round(st.distRight);
            (void)working.SetAttributeInPlace(elementId, "HorizontalAlignment", "Stretch", nullptr);
            (void)working.RemoveAttributeInPlace(elementId, "Width", nullptr);
        } else if (st.leftLocked) {
            m.left = std::round(st.distLeft);
            m.right = 0.0f;
            (void)working.SetAttributeInPlace(elementId, "HorizontalAlignment", "Left", nullptr);
            (void)working.SetAttributeInPlace(elementId, "Width", FormatCompactNumber(std::round(b->width)), nullptr);
        } else if (st.rightLocked) {
            m.left = 0.0f;
            m.right = std::round(st.distRight);
            (void)working.SetAttributeInPlace(elementId, "HorizontalAlignment", "Right", nullptr);
            (void)working.SetAttributeInPlace(elementId, "Width", FormatCompactNumber(std::round(b->width)), nullptr);
        } else {
            m.left = 0.0f;
            m.right = 0.0f;
            (void)working.SetAttributeInPlace(elementId, "HorizontalAlignment", "Center", nullptr);
            (void)working.SetAttributeInPlace(elementId, "Width", FormatCompactNumber(std::round(b->width)), nullptr);
        }
    } else {
        if (st.topLocked && st.bottomLocked) {
            m.top = std::round(st.distTop);
            m.bottom = std::round(st.distBottom);
            (void)working.SetAttributeInPlace(elementId, "VerticalAlignment", "Stretch", nullptr);
            (void)working.RemoveAttributeInPlace(elementId, "Height", nullptr);
        } else if (st.topLocked) {
            m.top = std::round(st.distTop);
            m.bottom = 0.0f;
            (void)working.SetAttributeInPlace(elementId, "VerticalAlignment", "Top", nullptr);
            (void)working.SetAttributeInPlace(elementId, "Height", FormatCompactNumber(std::round(b->height)), nullptr);
        } else if (st.bottomLocked) {
            m.top = 0.0f;
            m.bottom = std::round(st.distBottom);
            (void)working.SetAttributeInPlace(elementId, "VerticalAlignment", "Bottom", nullptr);
            (void)working.SetAttributeInPlace(elementId, "Height", FormatCompactNumber(std::round(b->height)), nullptr);
        } else {
            m.top = 0.0f;
            m.bottom = 0.0f;
            (void)working.SetAttributeInPlace(elementId, "VerticalAlignment", "Center", nullptr);
            (void)working.SetAttributeInPlace(elementId, "Height", FormatCompactNumber(std::round(b->height)), nullptr);
        }
    }
    (void)working.SetAttributeInPlace(elementId, "Margin", FormatThickness(m), nullptr);
    return session_.ApplySourcePatchFromDesigner(working.SourceText(), "Toggle XAML Anchor Chain");
}

bool XamlDesignerController::AlignSelectedElements(
    XamlAlignMode mode,
    float canvasW,
    float canvasH,
    std::string* outHint) {
    (void)canvasW;
    (void)canvasH;
    if (selectedElementIds_.empty() && selectedElementId_ >= 0) {
        selectedElementIds_.push_back(selectedElementId_);
    }
    if (selectedElementIds_.empty()) return false;
    for (const std::int32_t id : selectedElementIds_) {
        if (IsElementLocked(id)) {
            if (outHint) *outHint = "Locked elements cannot be aligned; unlock them first.";
            return false;
        }
    }

    const auto& dom = session_.Dom();
    const bool horizOp = (mode == XamlAlignMode::Left || mode == XamlAlignMode::CenterH || mode == XamlAlignMode::Right);

    // Check StackPanel main-axis conflict
    for (const std::int32_t id : selectedElementIds_) {
        const auto* el = dom.GetElement(id);
        if (!el || el->parentId < 0) continue;
        if (const auto* pEl = dom.GetElement(el->parentId)) {
            const std::string pTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
            if (pTag == "StackPanel") {
                bool stackHoriz = false;
                if (const auto ori = dom.GetAttributeValue(el->parentId, "Orientation")) {
                    stackHoriz = (ToLowerCopy(TrimSv(*ori)) == "horizontal");
                }
                if (stackHoriz == horizOp) {
                    if (outHint) *outHint = "StackPanel controls main-axis flow; modify StackPanel.Spacing instead.";
                    return false;
                }
            }
        }
    }

    aero::XamlDomDocument working = dom;

    // Mode 1: Single selection -> semantic alignment inside parent / Grid cell
    if (selectedElementIds_.size() == 1u) {
        const std::int32_t id = selectedElementIds_.front();
        const auto* el = working.GetElement(id);
        if (!el || el->parentId < 0) return false;

        if (const auto* pEl = working.GetElement(el->parentId)) {
            const std::string pTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
            if (pTag == "Canvas") {
                const auto* pb = FindElementBounds(el->parentId);
                const auto* b = FindElementBounds(id);
                if (!pb || !b) return false;
                if (mode == XamlAlignMode::Left) (void)working.SetAttributeInPlace(id, "Canvas.Left", "0", nullptr);
                else if (mode == XamlAlignMode::CenterH) (void)working.SetAttributeInPlace(id, "Canvas.Left", FormatCompactNumber(std::round((pb->width - b->width) * 0.5f)), nullptr);
                else if (mode == XamlAlignMode::Right) (void)working.SetAttributeInPlace(id, "Canvas.Left", FormatCompactNumber(std::round(std::max(0.0f, pb->width - b->width))), nullptr);
                else if (mode == XamlAlignMode::Top) (void)working.SetAttributeInPlace(id, "Canvas.Top", "0", nullptr);
                else if (mode == XamlAlignMode::CenterV) (void)working.SetAttributeInPlace(id, "Canvas.Top", FormatCompactNumber(std::round((pb->height - b->height) * 0.5f)), nullptr);
                else if (mode == XamlAlignMode::Bottom) (void)working.SetAttributeInPlace(id, "Canvas.Top", FormatCompactNumber(std::round(std::max(0.0f, pb->height - b->height))), nullptr);
                return session_.ApplySourcePatchFromDesigner(working.SourceText(), "Align XAML Control");
            }
        }

        ParsedThickness m{};
        if (const auto mAttr = working.GetAttributeValue(id, "Margin")) {
            m = ParseThicknessAttr(*mAttr);
        }
        if (horizOp) {
            m.left = 0.0f;
            m.right = 0.0f;
            const char* alignVal = (mode == XamlAlignMode::Left) ? "Left" : ((mode == XamlAlignMode::CenterH) ? "Center" : "Right");
            (void)working.SetAttributeInPlace(id, "HorizontalAlignment", alignVal, nullptr);
        } else {
            m.top = 0.0f;
            m.bottom = 0.0f;
            const char* alignVal = (mode == XamlAlignMode::Top) ? "Top" : ((mode == XamlAlignMode::CenterV) ? "Center" : "Bottom");
            (void)working.SetAttributeInPlace(id, "VerticalAlignment", alignVal, nullptr);
        }
        (void)working.SetAttributeInPlace(id, "Margin", FormatThickness(m), nullptr);
        return session_.ApplySourcePatchFromDesigner(working.SourceText(), "Align XAML Control");
    }

    // Mode 2: Multi-selection (>=2) -> align relative to Key Object
    const std::int32_t keyId = IsElementSelected(keyObjectElementId_)
        ? keyObjectElementId_
        : selectedElementIds_.front();
    const DesignerElementBounds* keyB = FindElementBounds(keyId);
    if (!keyB) return false;

    for (const std::int32_t id : selectedElementIds_) {
        if (id == keyId) continue;
        const DesignerElementBounds* b = FindElementBounds(id);
        const auto* el = working.GetElement(id);
        if (!b || !el || el->parentId < 0) continue;

        float targetX = b->x;
        float targetY = b->y;
        if (mode == XamlAlignMode::Left) targetX = keyB->x;
        else if (mode == XamlAlignMode::CenterH) targetX = keyB->x + (keyB->width - b->width) * 0.5f;
        else if (mode == XamlAlignMode::Right) targetX = keyB->x + keyB->width - b->width;
        else if (mode == XamlAlignMode::Top) targetY = keyB->y;
        else if (mode == XamlAlignMode::CenterV) targetY = keyB->y + (keyB->height - b->height) * 0.5f;
        else if (mode == XamlAlignMode::Bottom) targetY = keyB->y + keyB->height - b->height;

        const auto* pEl = working.GetElement(el->parentId);
        const std::string pTag = pEl ? (pEl->localName.empty() ? pEl->rawName : pEl->localName) : "";
        const auto* pb = FindElementBounds(el->parentId);
        const float originX = pb ? pb->x : 0.0f;
        const float originY = pb ? pb->y : 0.0f;

        if (pTag == "Canvas") {
            if (horizOp) (void)working.SetAttributeInPlace(id, "Canvas.Left", FormatCompactNumber(std::round(targetX - originX)), nullptr);
            else (void)working.SetAttributeInPlace(id, "Canvas.Top", FormatCompactNumber(std::round(targetY - originY)), nullptr);
        } else {
            ParsedThickness m{};
            if (const auto mAttr = working.GetAttributeValue(id, "Margin")) m = ParseThicknessAttr(*mAttr);
            if (horizOp) {
                m.left = std::max(0.0f, std::round(targetX - originX));
                m.right = 0.0f;
                (void)working.SetAttributeInPlace(id, "HorizontalAlignment", "Left", nullptr);
            } else {
                m.top = std::max(0.0f, std::round(targetY - originY));
                m.bottom = 0.0f;
                (void)working.SetAttributeInPlace(id, "VerticalAlignment", "Top", nullptr);
            }
            (void)working.SetAttributeInPlace(id, "Margin", FormatThickness(m), nullptr);
        }
    }
    return session_.ApplySourcePatchFromDesigner(working.SourceText(), "Align XAML Selection to Key Object");
}

bool XamlDesignerController::DistributeSelectedElements(
    bool horizontal,
    std::string* outHint) {
    if (selectedElementIds_.size() < 3u) {
        if (outHint) *outHint = "Select at least 3 controls to distribute spacing evenly.";
        return false;
    }
    for (const std::int32_t id : selectedElementIds_) {
        if (IsElementLocked(id)) {
            if (outHint) *outHint = "Locked elements cannot be distributed; unlock them first.";
            return false;
        }
    }

    const auto& dom = session_.Dom();
    struct ItemRef {
        std::int32_t id = -1;
        const DesignerElementBounds* bounds = nullptr;
    };
    std::vector<ItemRef> items;
    for (const std::int32_t id : selectedElementIds_) {
        const auto* el = dom.GetElement(id);
        if (!el || el->parentId < 0) continue;
        if (const auto* pEl = dom.GetElement(el->parentId)) {
            const std::string pTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
            if (pTag == "StackPanel") {
                bool stackHoriz = false;
                if (const auto ori = dom.GetAttributeValue(el->parentId, "Orientation")) {
                    stackHoriz = (ToLowerCopy(TrimSv(*ori)) == "horizontal");
                }
                if (stackHoriz == horizontal) {
                    if (outHint) *outHint = "StackPanel distributes children via StackPanel.Spacing.";
                    return false;
                }
            }
        }
        if (const auto* b = FindElementBounds(id)) {
            items.push_back(ItemRef{id, b});
        }
    }
    if (items.size() < 3u) return false;

    std::sort(items.begin(), items.end(), [&](const ItemRef& a, const ItemRef& b) {
        return horizontal ? (a.bounds->x < b.bounds->x) : (a.bounds->y < b.bounds->y);
    });

    const float startEdge = horizontal ? items.front().bounds->x : items.front().bounds->y;
    const float endEdge = horizontal
        ? (items.back().bounds->x + items.back().bounds->width)
        : (items.back().bounds->y + items.back().bounds->height);
    float totalSize = 0.0f;
    for (const auto& it : items) {
        totalSize += horizontal ? it.bounds->width : it.bounds->height;
    }
    const float gap = (endEdge - startEdge - totalSize) / static_cast<float>(items.size() - 1u);

    aero::XamlDomDocument working = dom;
    float cursor = startEdge + (horizontal ? items.front().bounds->width : items.front().bounds->height) + gap;
    for (std::size_t i = 1u; i + 1u < items.size(); ++i) {
        const std::int32_t id = items[i].id;
        const auto* el = working.GetElement(id);
        const auto* pEl = el ? working.GetElement(el->parentId) : nullptr;
        const std::string pTag = pEl ? (pEl->localName.empty() ? pEl->rawName : pEl->localName) : "";
        const auto* pb = el ? FindElementBounds(el->parentId) : nullptr;
        const float origin = horizontal ? (pb ? pb->x : 0.0f) : (pb ? pb->y : 0.0f);

        if (pTag == "Canvas") {
            (void)working.SetAttributeInPlace(
                id,
                horizontal ? "Canvas.Left" : "Canvas.Top",
                FormatCompactNumber(std::round(cursor - origin)),
                nullptr);
        } else {
            ParsedThickness m{};
            if (const auto mAttr = working.GetAttributeValue(id, "Margin")) m = ParseThicknessAttr(*mAttr);
            if (horizontal) {
                m.left = std::max(0.0f, std::round(cursor - origin));
                m.right = 0.0f;
                (void)working.SetAttributeInPlace(id, "HorizontalAlignment", "Left", nullptr);
            } else {
                m.top = std::max(0.0f, std::round(cursor - origin));
                m.bottom = 0.0f;
                (void)working.SetAttributeInPlace(id, "VerticalAlignment", "Top", nullptr);
            }
            (void)working.SetAttributeInPlace(id, "Margin", FormatThickness(m), nullptr);
        }
        cursor += (horizontal ? items[i].bounds->width : items[i].bounds->height) + gap;
    }
    return session_.ApplySourcePatchFromDesigner(working.SourceText(), "Distribute XAML Selection");
}

const std::vector<PaletteControlTemplate>& XamlDesignerController::PaletteControlTemplates() {
    static const std::vector<PaletteControlTemplate> kTemplates = {
        {"Button", "Button", "Built-in", "<Button Content=\"Button\" Width=\"120\" Height=\"32\" />"},
        {"TextBlock", "TextBlock", "Built-in", "<TextBlock Text=\"TextBlock\" Foreground=\"#E5E7EB\" FontSize=\"14\" />"},
        {"TextBox", "TextBox", "Built-in", "<TextBox Text=\"\" Width=\"180\" Height=\"28\" PlaceholderText=\"Input...\" />"},
        {"Slider", "Slider", "Built-in", "<Slider Minimum=\"0\" Maximum=\"100\" Value=\"50\" Width=\"160\" />"},
        {"ProgressBar", "ProgressBar", "Built-in", "<ProgressBar Minimum=\"0\" Maximum=\"100\" Value=\"78\" Width=\"180\" Height=\"16\" />"},
        {"CheckBox", "CheckBox", "Built-in", "<CheckBox Content=\"CheckBox\" IsChecked=\"False\" />"},
        {"RadioButton", "RadioButton", "Built-in", "<RadioButton Content=\"Option\" IsChecked=\"False\" />"},
        {"ToggleButton", "ToggleButton", "Built-in", "<ToggleButton Content=\"Toggle\" Width=\"96\" Height=\"30\" />"},
        {"ComboBox", "ComboBox", "Built-in", "<ComboBox Width=\"160\" Height=\"28\" />"},
        {"ListBox", "ListBox", "Built-in", "<ListBox Width=\"180\" Height=\"120\" />"},
        {"ItemsControl", "ItemsControl", "Built-in", "<ItemsControl Width=\"180\" Height=\"120\" />"},
        {"TabControl", "TabControl", "Built-in", "<TabControl Width=\"240\" Height=\"140\" />"},
        {"Expander", "Expander", "Built-in", "<Expander Header=\"Section\" IsExpanded=\"True\" Width=\"200\" />"},
        {"Grid", "Grid", "Built-in", "<Grid></Grid>"},
        {"StackPanel", "StackPanel", "Built-in", "<StackPanel Orientation=\"Vertical\" Spacing=\"6\"></StackPanel>"},
        {"Canvas", "Canvas", "Built-in", "<Canvas Width=\"320\" Height=\"200\"></Canvas>"},
        {"WrapPanel", "WrapPanel", "Built-in", "<WrapPanel Orientation=\"Horizontal\"></WrapPanel>"},
        {"DockPanel", "DockPanel", "Built-in", "<DockPanel></DockPanel>"},
        {"UniformGrid", "UniformGrid", "Built-in", "<UniformGrid Columns=\"2\" Width=\"200\" Height=\"120\"></UniformGrid>"},
        {"Viewbox", "Viewbox", "Built-in", "<Viewbox Width=\"160\" Height=\"100\"></Viewbox>"},
        {"ScrollViewer", "ScrollViewer", "Built-in", "<ScrollViewer></ScrollViewer>"},
        {"Border", "Border", "Built-in", "<Border Background=\"#1E2636\" BorderBrush=\"#293448\" BorderThickness=\"1\" CornerRadius=\"6\" Padding=\"8\"></Border>"},
        {"Rectangle", "Rectangle", "Built-in", "<Rectangle Fill=\"#2563EB\" RadiusX=\"2\" RadiusY=\"2\" Width=\"96\" Height=\"64\" />"},
        {"Ellipse", "Ellipse", "Built-in", "<Ellipse Fill=\"#06B6D4\" Width=\"64\" Height=\"64\" />"},
        {"Line", "Line", "Built-in", "<Line X1=\"1\" Y1=\"1\" X2=\"139\" Y2=\"1\" Stroke=\"#60A5FA\" StrokeThickness=\"2\" Width=\"140\" Height=\"2\" />"},
        {"Image", "Image", "Built-in", "<Image Width=\"96\" Height=\"96\" Stretch=\"Uniform\" />"},
        {"RenderTargetView", "3D RenderTargetView", "Built-in", "<Image Source=\"viewport://scene_main\" Width=\"180\" Height=\"102\" Stretch=\"UniformToFill\" />"},
        {"PathChamfer", "Sci-Fi Chamfer Frame", "Templates", "<Path Data=\"M14,2 H220 L232,14 V50 L220,62 H14 L2,50 V14 Z\" Fill=\"#261E2636\" Stroke=\"#06B6D4\" StrokeThickness=\"1.5\" Width=\"236\" Height=\"64\" Stretch=\"None\" />"},
        {"PathHex", "Sci-Fi Hex Slot", "Templates", "<Path Data=\"M 28,2 L 54,17 V 47 L 28,62 L 2,47 V 17 Z\" Fill=\"#1E2636\" Stroke=\"#3B82F6\" StrokeThickness=\"1.5\" Width=\"56\" Height=\"64\" Stretch=\"None\" />"},
        {"SkillSlot", "HUD SkillSlot Card", "UserControls", "<Border Width=\"56\" Height=\"56\" Background=\"#1E2636\" BorderBrush=\"#3B82F6\" BorderThickness=\"1.5\" CornerRadius=\"6\" Padding=\"4\"><TextBlock Text=\"Q\" FontSize=\"11\" FontWeight=\"Bold\" Foreground=\"#60A5FA\" HorizontalAlignment=\"Right\" VerticalAlignment=\"Bottom\"/></Border>"},
        {"HealthHudBar", "Sci-Fi Health Bar", "Templates", "<Border Width=\"240\" Height=\"26\" Background=\"#141923\" BorderBrush=\"#06B6D4\" BorderThickness=\"1\" CornerRadius=\"4\" Padding=\"3\"><ProgressBar Minimum=\"0\" Maximum=\"100\" Value=\"78\" Foreground=\"#22C55E\"/></Border>"},
    };
    return kTemplates;
}

bool XamlDesignerController::InsertPaletteControl(
    std::int32_t parentElementId,
    std::string_view controlKind) {
    const std::string kindLow = ToLowerCopy(TrimSv(controlKind));
    for (const auto& tpl : PaletteControlTemplates()) {
        if (ToLowerCopy(tpl.kind) == kindLow) {
            return session_.InsertChildControlFromPalette(parentElementId, tpl.xamlSnippet);
        }
    }
    return false;
}

bool XamlDesignerController::InsertPaletteControlAt(
    float localX,
    float localY,
    std::string_view controlKind,
    std::int32_t explicitParentId) {
    return InsertPaletteControlRect(
        localX,
        localY,
        0.0f,
        0.0f,
        controlKind,
        explicitParentId,
        SingleChildConflictMode::AutoWrapInGrid);
}

bool XamlDesignerController::InsertPaletteControlRect(
    float localX,
    float localY,
    float drawW,
    float drawH,
    std::string_view controlKind,
    std::int32_t explicitParentId,
    SingleChildConflictMode conflictMode,
    float canvasW,
    float canvasH,
    bool lineRising,
    std::string_view authoredSnippet) {
    const std::string kindLow = ToLowerCopy(TrimSv(controlKind));
    std::string snippet(authoredSnippet);
    if (snippet.empty()) {
        for (const auto& tpl : PaletteControlTemplates()) {
            if (ToLowerCopy(tpl.kind) == kindLow) {
                snippet = tpl.xamlSnippet;
                break;
            }
        }
    }
    if (snippet.empty()) return false;

    auto isContainerTag = [](std::string_view tag) {
        return IsMultiChildPanelTag(tag) || IsSingleChildContainerTag(tag);
    };

    const auto& dom = session_.Dom();
    std::int32_t parentId = explicitParentId;
    const DesignerElementBounds* parentBounds = nullptr;
    if (parentId >= 0) {
        parentBounds = FindElementBounds(parentId);
    } else {
        int bestDepth = -1;
        for (const auto& b : elementBounds_) {
            if (!isContainerTag(b.tagName)) continue;
            if (localX >= b.x && localX <= b.x + b.width &&
                localY >= b.y && localY <= b.y + b.height &&
                b.depth >= bestDepth) {
                bestDepth = b.depth;
                parentId = b.elementId;
                parentBounds = &b;
            }
        }
        if (parentId < 0) {
            if (selectedElementId_ >= 0) {
                if (const auto* sel = dom.GetElement(selectedElementId_)) {
                    const std::string tag = sel->localName.empty() ? sel->rawName : sel->localName;
                    if (isContainerTag(tag)) {
                        parentId = selectedElementId_;
                        parentBounds = FindElementBounds(parentId);
                    }
                }
            }
            if (parentId < 0 && !elementBounds_.empty()) {
                parentId = elementBounds_.front().elementId;
                parentBounds = &elementBounds_.front();
            }
            if (parentId < 0) parentId = 0;
        }
    }

    const auto* pEl = dom.GetElement(parentId);
    if (!pEl || (!authoredSnippet.empty() && IsElementLocked(parentId))) return false;
    const std::string pTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
    if (!authoredSnippet.empty() && !isContainerTag(pTag)) return false;

    // Collect visual children of parentId
    std::vector<std::int32_t> visualChildren;
    for (const std::int32_t cid : pEl->children) {
        if (const auto* ch = dom.GetElement(cid)) {
            const std::string cTag = ch->localName.empty() ? ch->rawName : ch->localName;
            if (!IsNonVisualXamlTag(cTag)) visualChildren.push_back(cid);
        }
    }

    // Helper to patch snippet attributes via temporary DOM
    auto decorateSnippet = [&](std::function<void(aero::XamlDomDocument&, std::int32_t)> fn) {
        aero::XamlDomDocument tmpDoc;
        if (aero::XamlDomDocument::Parse(snippet, tmpDoc, nullptr) && tmpDoc.RootElementId() >= 0) {
            fn(tmpDoc, tmpDoc.RootElementId());
            snippet = tmpDoc.SourceText();
        }
    };

    if (kindLow == "line" && std::isfinite(drawW) && std::isfinite(drawH) &&
        (drawW >= 4.0f || drawH >= 4.0f)) {
        // Line endpoints in AeroGUI are local coordinates (not normalized Shape
        // vertices). Fit the author's line to the drawn box, including a pure
        // horizontal or vertical drag and half-stroke padding.
        decorateSnippet([&](aero::XamlDomDocument& d, std::int32_t rId) {
            const float w = std::max(2.0f, std::round(drawW));
            const float h = std::max(2.0f, std::round(drawH));
            (void)d.SetAttributeInPlace(rId, "Width", FormatCompactNumber(w));
            (void)d.SetAttributeInPlace(rId, "Height", FormatCompactNumber(h));
            (void)d.SetAttributeInPlace(rId, "X2", FormatCompactNumber(w - 1.0f));
            (void)d.SetAttributeInPlace(rId, lineRising ? "Y1" : "Y2", FormatCompactNumber(h - 1.0f));
        });
    } else if (drawW >= 12.0f && drawH >= 12.0f) {
        decorateSnippet([&](aero::XamlDomDocument& d, std::int32_t rId) {
            (void)d.SetAttributeInPlace(rId, "Width", FormatCompactNumber(std::round(drawW)), nullptr);
            (void)d.SetAttributeInPlace(rId, "Height", FormatCompactNumber(std::round(drawH)), nullptr);
        });
    }

    // Rule 4: Single-child container conflict handling (Border / Button / ScrollViewer)
    if (IsSingleChildContainerTag(pTag) && !visualChildren.empty()) {
        if (conflictMode == SingleChildConflictMode::Reject) {
            return false;
        }
        aero::XamlDomDocument working = dom;
        if (conflictMode == SingleChildConflictMode::ReplaceExisting) {
            for (const std::int32_t cid : visualChildren) {
                (void)working.RemoveElementInPlace(cid, nullptr);
            }
            if (!working.InsertChildInPlace(parentId, snippet, 4u, nullptr)) return false;
            return session_.ApplySourcePatchFromDesigner(working.SourceText(), "Replace Container Content");
        }
        // AutoWrapInGrid: wrap existing child in <Grid> and append the new control
        if (!xaml_ops::WrapElementsInPlace(working, visualChildren, "Grid", "", 4u, nullptr)) {
            return false;
        }
        const auto* updatedParent = working.GetElement(parentId);
        std::int32_t newGridId = -1;
        if (updatedParent) {
            for (const std::int32_t cid : updatedParent->children) {
                if (const auto* cEl = working.GetElement(cid)) {
                    const std::string ct = cEl->localName.empty() ? cEl->rawName : cEl->localName;
                    if (ct == "Grid") { newGridId = cid; break; }
                }
            }
        }
        if (newGridId < 0 || !working.InsertChildInPlace(newGridId, snippet, 4u, nullptr)) {
            return false;
        }
        return session_.ApplySourcePatchFromDesigner(working.SourceText(), "Wrap Both in Grid & Insert");
    }

    const float px = parentBounds ? parentBounds->x : 0.0f;
    const float py = parentBounds ? parentBounds->y : 0.0f;
    float relX = std::max(0.0f, localX - px);
    float relY = std::max(0.0f, localY - py);

    // Rule 2: StackPanel / WrapPanel -> slot-indexed insertion without positional Margin
    if (pTag == "StackPanel" || pTag == "WrapPanel") {
        bool horiz = (pTag == "WrapPanel");
        if (pTag == "StackPanel") {
            if (const auto ori = dom.GetAttributeValue(parentId, "Orientation")) {
                horiz = (ToLowerCopy(TrimSv(*ori)) == "horizontal");
            }
        }
        std::size_t insertSlot = pEl->children.size();
        for (std::size_t idx = 0u; idx < pEl->children.size(); ++idx) {
            const std::int32_t cid = pEl->children[idx];
            const auto* cb = FindElementBounds(cid);
            if (!cb || IsNonVisualXamlTag(cb->tagName)) continue;
            const float mid = horiz ? (cb->x + cb->width * 0.5f) : (cb->y + cb->height * 0.5f);
            if ((horiz ? localX : localY) < mid) {
                insertSlot = idx;
                break;
            }
        }
        return session_.InsertChildAtIndexFromDesigner(parentId, insertSlot, snippet);
    }

    // Rule 3: Canvas -> integer RoundLayout Canvas.Left / Canvas.Top
    if (pTag == "Canvas") {
        const float roundX = std::round(relX);
        const float roundY = std::round(relY);
        decorateSnippet([&](aero::XamlDomDocument& d, std::int32_t rId) {
            (void)d.SetAttributeInPlace(rId, "Canvas.Left", FormatCompactNumber(roundX), nullptr);
            (void)d.SetAttributeInPlace(rId, "Canvas.Top", FormatCompactNumber(roundY), nullptr);
        });
        return session_.InsertChildControlFromPalette(parentId, snippet);
    }

    // Rule 1: Grid -> resolve target [Row, Col] & [RowSpan, ColumnSpan] + cell-relative Margin
    if (pTag == "Grid") {
        const auto tracks = InspectGridTracks(parentId, canvasW, canvasH);
        int col0 = 0, col1 = 0, row0 = 0, row1 = 0;
        float colStartPx = 0.0f, rowStartPx = 0.0f;
        const float endRelX = relX + std::max(0.0f, drawW);
        const float endRelY = relY + std::max(0.0f, drawH);

        bool foundCol0 = false, foundRow0 = false;
        for (const auto& tr : tracks) {
            if (tr.isColumn) {
                if (!foundCol0 && relX <= tr.startPx + tr.lengthPx) {
                    col0 = tr.index;
                    col1 = tr.index;
                    colStartPx = tr.startPx;
                    foundCol0 = true;
                }
                if (foundCol0 && drawW > 8.0f && endRelX > tr.startPx + 4.0f) {
                    col1 = std::max(col1, tr.index);
                }
            } else {
                if (!foundRow0 && relY <= tr.startPx + tr.lengthPx) {
                    row0 = tr.index;
                    row1 = tr.index;
                    rowStartPx = tr.startPx;
                    foundRow0 = true;
                }
                if (foundRow0 && drawH > 8.0f && endRelY > tr.startPx + 4.0f) {
                    row1 = std::max(row1, tr.index);
                }
            }
        }
        const float cellRelX = std::max(0.0f, std::round(relX - colStartPx));
        const float cellRelY = std::max(0.0f, std::round(relY - rowStartPx));
        const int colSpan = std::max(1, col1 - col0 + 1);
        const int rowSpan = std::max(1, row1 - row0 + 1);

        decorateSnippet([&](aero::XamlDomDocument& d, std::int32_t rId) {
            if (row0 > 0) (void)d.SetAttributeInPlace(rId, "Grid.Row", std::to_string(row0), nullptr);
            if (col0 > 0) (void)d.SetAttributeInPlace(rId, "Grid.Column", std::to_string(col0), nullptr);
            if (rowSpan > 1) (void)d.SetAttributeInPlace(rId, "Grid.RowSpan", std::to_string(rowSpan), nullptr);
            if (colSpan > 1) (void)d.SetAttributeInPlace(rId, "Grid.ColumnSpan", std::to_string(colSpan), nullptr);
            (void)d.SetAttributeInPlace(rId, "HorizontalAlignment", "Left", nullptr);
            (void)d.SetAttributeInPlace(rId, "VerticalAlignment", "Top", nullptr);
            (void)d.SetAttributeInPlace(
                rId,
                "Margin",
                FormatCompactNumber(cellRelX) + "," + FormatCompactNumber(cellRelY) + ",0,0",
                nullptr);
        });
        return session_.InsertChildControlFromPalette(parentId, snippet);
    }

    // Default container fallback
    decorateSnippet([&](aero::XamlDomDocument& d, std::int32_t rId) {
        (void)d.SetAttributeInPlace(
            rId,
            "Margin",
            FormatCompactNumber(relX) + "," + FormatCompactNumber(relY) + ",0,0",
            nullptr);
    });
    return session_.InsertChildControlFromPalette(parentId, snippet);
}

bool XamlDesignerController::WrapSelectedInContainer(
    std::string_view wrapperTag, float canvasW, float canvasH) {
    const auto& dom = session_.Dom();
    const auto& ids = selectedElementIds_;
    if (ids.empty() || (wrapperTag != "Grid" && wrapperTag != "Border" && wrapperTag != "Canvas" &&
                        wrapperTag != "StackPanel") ||
        (wrapperTag == "Border" && ids.size() != 1u)) return false;

    const auto* first = dom.GetElement(ids.front());
    const auto* parent = first ? dom.GetElement(first->parentId) : nullptr;
    if (!parent || IsElementLocked(parent->id)) return false;
    std::vector<std::size_t> indices;
    for (auto id : ids) {
        const auto* node = dom.GetElement(id);
        if (!node || node->parentId != parent->id || IsElementLocked(id) ||
            IsNonVisualXamlTag(node->localName) || HasAncestorReference(dom, *node)) return false;
        const auto slot = std::find(parent->children.begin(), parent->children.end(), id);
        if (slot == parent->children.end()) return false;
        indices.push_back(static_cast<std::size_t>(slot - parent->children.begin()));
    }
    std::sort(indices.begin(), indices.end());
    // Combining non-contiguous siblings would also change their layering/order.
    if (indices.back() - indices.front() + 1u != ids.size()) return false;

    aero::XamlDomDocument working = dom;
    std::string wrapperAttrs;
    const auto appendAttr = [&](const char* name, std::string_view value) {
        if (!wrapperAttrs.empty()) wrapperAttrs += ' ';
        wrapperAttrs += std::string(name) + "=\"" + aero::EncodeXmlAttributeValue(value) + "\"";
    };
    if (parent->localName == "Canvas" && wrapperTag != "StackPanel") {
        if (!FindElementBounds(first->id)) (void)ComputeFallbackVisualBounds(canvasW, canvasH);
        float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
        std::vector<std::pair<float, float>> positions;
        for (auto id : ids) {
            for (const char* key : {"Canvas.Right", "Canvas.Bottom", "Margin", "Style"}) {
                if (dom.FindAttribute(id, key) || HasAuthoredExpression(dom, id, key)) return false;
            }
            if (wrapperTag != "Canvas") {
                for (const char* key : {"HorizontalAlignment", "VerticalAlignment"}) {
                    if (dom.FindAttribute(id, key) || HasAuthoredExpression(dom, id, key)) return false;
                }
            }
            float x, y;
            const auto* bounds = FindElementBounds(id);
            if (!bounds || !ReadLayoutScalar(dom, id, "Canvas.Left", x) ||
                !ReadLayoutScalar(dom, id, "Canvas.Top", y)) return false;
            if (positions.empty()) {
                left = x; top = y; right = x + bounds->width; bottom = y + bounds->height;
            } else {
                left = std::min(left, x); top = std::min(top, y);
                right = std::max(right, x + bounds->width); bottom = std::max(bottom, y + bounds->height);
            }
            positions.emplace_back(x, y);
        }
        appendAttr("Canvas.Left", LayoutNumber(left));
        appendAttr("Canvas.Top", LayoutNumber(top));
        appendAttr("Width", LayoutNumber(std::max(0.0f, right - left)));
        appendAttr("Height", LayoutNumber(std::max(0.0f, bottom - top)));
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const auto id = ids[i];
            const auto x = LayoutNumber(positions[i].first - left);
            const auto y = LayoutNumber(positions[i].second - top);
            if (wrapperTag == "Canvas") {
                if (!working.SetAttributeInPlace(id, "Canvas.Left", x) ||
                    !working.SetAttributeInPlace(id, "Canvas.Top", y)) return false;
            } else {
                (void)working.RemoveAttributeInPlace(id, "Canvas.Left");
                (void)working.RemoveAttributeInPlace(id, "Canvas.Top");
                if (!working.SetAttributeInPlace(id, "HorizontalAlignment", "Left") ||
                    !working.SetAttributeInPlace(id, "VerticalAlignment", "Top") ||
                    !working.SetAttributeInPlace(id, "Margin", x + "," + y + ",0,0")) return false;
            }
        }
    } else if (parent->localName == "Grid" && (wrapperTag == "Grid" || wrapperTag == "Border")) {
        // A transparent wrapper stays in the same Grid cell/span; children
        // keep their own Margin/Alignment, including bindings on those values.
        for (const char* key : {"Grid.Row", "Grid.Column", "Grid.RowSpan", "Grid.ColumnSpan"}) {
            const auto firstValue = dom.GetAttributeValue(first->id, key);
            const std::string_view fallback = std::string_view(key).find("Span") != std::string_view::npos ? "1" : "0";
            for (const auto id : ids) {
                if (HasAuthoredExpression(dom, id, key) ||
                    dom.GetAttributeValue(id, key).value_or(fallback) != firstValue.value_or(fallback)) return false;
                if (dom.FindAttribute(id, key) && !working.RemoveAttributeInPlace(id, key)) return false;
            }
            if (firstValue) appendAttr(key, *firstValue);
        }
    } else if (parent->localName == "StackPanel" && wrapperTag == "StackPanel") {
        // Contiguous runs can be nested into the same flow orientation.
        for (const char* key : {"Orientation", "Spacing"}) {
            if (HasAuthoredExpression(dom, parent->id, key)) return false;
            if (const auto value = dom.GetAttributeValue(parent->id, key)) appendAttr(key, *value);
        }
    } else {
        return false;
    }

    const auto parentId = parent->id;
    if (!xaml_ops::WrapElementsInPlace(working, ids, wrapperTag, wrapperAttrs, 4u, nullptr)) return false;
    if (!session_.ApplySourcePatchFromDesigner(working.SourceText(), "Wrap in <" + std::string(wrapperTag) + ">")) return false;
    // The old first child ID is now the wrapper position, not necessarily
    // the key object selected before a multi-selection.
    if (const auto* updated = session_.Dom().GetElement(parentId); updated && indices.front() < updated->children.size()) {
        SelectElement(updated->children[indices.front()]);
    }
    return true;
}

bool XamlDesignerController::IsElementLocked(std::int32_t elementId) const noexcept {
    if (elementId < 0) return false;
    if (const auto* el = session_.Dom().GetElement(elementId)) {
        for (const auto& attr : el->attributes) {
            if ((attr.rawName == "d:IsLocked" || (attr.prefix == "d" && attr.localName == "IsLocked")) &&
                ToLowerCopy(TrimSv(attr.value)) == "true") {
                return true;
            }
        }
    }
    return false;
}

void XamlDesignerController::SetElementLocked(std::int32_t elementId, bool locked) {
    if (IsElementLocked(elementId) != locked) (void)ToggleElementDesignLocked(elementId);
}

bool XamlDesignerController::ToggleElementLocked(std::int32_t elementId) {
    return ToggleElementDesignLocked(elementId);
}

bool XamlDesignerController::ToggleElementDesignLocked(std::int32_t elementId) {
    aero::XamlDomDocument working = session_.Dom();
    if (!working.GetElement(elementId)) return false;

    const bool next = !IsElementLocked(elementId);
    if (next) {
        EnsureDesignTimeNamespacesInDom(working);
        if (!working.SetAttributeInPlace(elementId, "d:IsLocked", "True", nullptr)) return false;
    } else if (!working.RemoveAttributeInPlace(elementId, "d:IsLocked", nullptr)) {
        return true;
    }
    // One source of truth across undo/redo and DOM reparses.
    (void)session_.ApplySourcePatchFromDesigner(
        working.SourceText(),
        next ? "Lock Element at Design Time (d:IsLocked)" : "Unlock Element at Design Time");
    return IsElementLocked(elementId);
}

bool XamlDesignerController::DeleteSelectedElements() {
    const auto& dom = session_.Dom();
    std::unordered_set<std::int32_t> eligible;
    for (const auto id : selectedElementIds_) {
        const auto* node = dom.GetElement(id);
        if (!node || id == dom.RootElementId() || id == isolatedScopeElementId_ ||
            IsNonVisualXamlTag(node->localName)) continue;
        bool locked = false;
        for (const auto* cur = node; cur; cur = dom.GetElement(cur->parentId)) {
            if (IsElementLocked(cur->id)) { locked = true; break; }
        }
        if (!locked) {
            for (const auto& descendant : dom.Elements()) {
                if (descendant.fullSpan.startOffset >= node->fullSpan.startOffset &&
                    descendant.fullSpan.endOffset <= node->fullSpan.endOffset &&
                    IsElementLocked(descendant.id)) { locked = true; break; }
            }
        }
        if (!locked) eligible.insert(id);
    }
    std::vector<aero::XamlTextPatch> patches;
    for (const auto id : selectedElementIds_) {
        if (eligible.count(id) == 0u) continue;
        const auto* node = dom.GetElement(id);
        bool ancestorSelected = false;
        for (const auto* p = dom.GetElement(node->parentId); p; p = dom.GetElement(p->parentId)) {
            if (eligible.count(p->id) != 0u) { ancestorSelected = true; break; }
        }
        if (!ancestorSelected) {
            patches.push_back({node->fullSpan.startOffset, node->fullSpan.Length(), {}});
        }
    }
    if (patches.empty()) return false;
    if (!session_.ApplySourcePatchFromDesigner(aero::XamlDomDocument::ApplyPatches(
        dom.SourceText(), std::move(patches)), "Delete XAML Selection")) return false;
    SelectElement(-1);
    return true;
}

bool XamlDesignerController::DuplicateSelectedElement(
    std::optional<XamlCanvasCloneOffset> canvasOffset) {
    if (selectedElementId_ < 0 || selectedElementId_ == session_.Dom().RootElementId()) {
        return false;
    }
    aero::XamlDomDocument working = session_.Dom();
    const auto* origEl = working.GetElement(selectedElementId_);
    if (!origEl || origEl->parentId < 0) return false;

    std::int32_t targetId = selectedElementId_;

    const auto* parentEl = working.GetElement(origEl->parentId);
    if (!parentEl) return false;
    const std::string pTag = parentEl->localName.empty() ? parentEl->rawName : parentEl->localName;
    if (canvasOffset) {
        if (pTag != "Canvas" || selectedElementIds_.size() != 1u ||
            IsNonVisualXamlTag(origEl->localName) || !IsElementEffectivelyVisible(targetId) ||
            !std::isfinite(canvasOffset->x) || !std::isfinite(canvasOffset->y) ||
            (std::fabs(canvasOffset->x) < 0.001f && std::fabs(canvasOffset->y) < 0.001f)) return false;
        for (const auto* node = origEl; node; node = working.GetElement(node->parentId)) {
            if (IsElementLocked(node->id)) return false;
        }
    }
    if (IsSingleChildContainerTag(pTag)) {
        const auto parentId = parentEl->id;
        const auto slot = std::find(parentEl->children.begin(), parentEl->children.end(), targetId);
        if (slot == parentEl->children.end()) return false;
        const auto index = static_cast<std::size_t>(slot - parentEl->children.begin());
        if (!xaml_ops::WrapElementsInPlace(working, {targetId}, "Grid", {}, 2u, nullptr)) return false;
        const auto* owner = working.GetElement(parentId);
        const auto* wrapper = owner && index < owner->children.size() ? working.GetElement(owner->children[index]) : nullptr;
        targetId = wrapper && !wrapper->children.empty() ? wrapper->children.front() : -1;
        if (targetId < 0) return false;
    }

    const auto* srcEl = working.GetElement(targetId);
    if (!srcEl || srcEl->parentId < 0) return false;
    const std::int32_t parentAfter = srcEl->parentId;
    const auto* effParent = working.GetElement(parentAfter);
    if (!effParent) return false;
    const std::string effPTag = effParent->localName.empty() ? effParent->rawName : effParent->localName;

    std::size_t insertIdx = effParent->children.size();
    for (std::size_t ci = 0u; ci < effParent->children.size(); ++ci) {
        if (effParent->children[ci] == targetId) {
            insertIdx = ci + 1u;
            break;
        }
    }

    const std::string& fullSrc = working.SourceText();
    if (srcEl->fullSpan.endOffset > fullSrc.size() || srcEl->fullSpan.startOffset >= srcEl->fullSpan.endOffset) {
        return false;
    }
    const auto span = srcEl->fullSpan;
    const auto scope = xaml_ops::NameScopeOf(working, targetId);
    const auto isCopied = [&](const aero::XamlDomElement& node) {
        return node.fullSpan.startOffset >= span.startOffset && node.fullSpan.endOffset <= span.endOffset;
    };
    std::unordered_map<std::string, std::size_t> nameCounts;
    for (const auto& node : working.Elements()) {
        if (xaml_ops::NameScopeOf(working, node.id) != scope) continue;
        const auto name = GetElementNameAttr(working, node.id);
        if (!name.empty()) ++nameCounts[name];
    }
    std::vector<std::pair<std::string, std::string>> renames;
    std::vector<aero::XamlTextPatch> copyPatches;
    // Template scopes wholly inside the copied subtree are new independent
    // scopes; only the scope shared by source and duplicate needs new names.
    for (const auto& node : working.Elements()) {
        if (xaml_ops::NameScopeOf(working, node.id) != scope || !isCopied(node)) continue;
        const auto name = GetElementNameAttr(working, node.id);
        if (name.empty()) continue;
        if (nameCounts[name] != 1u) return false; // Already ambiguous: don't guess.
        std::string nextName = name + "_Copy";
        for (unsigned suffix = 2u; nameCounts.count(nextName); ++suffix) {
            nextName = name + "_Copy" + std::to_string(suffix);
        }
        nameCounts.emplace(nextName, 1u);
        renames.emplace_back(name, nextName);
        const auto patch = working.BuildSetAttributePatch(node.id,
            working.FindAttribute(node.id, "x:Name") ? "x:Name" : "Name", nextName);
        if (!patch) return false;
        copyPatches.push_back(*patch);
    }
    for (const auto& node : working.Elements()) {
        if (xaml_ops::NameScopeOf(working, node.id) != scope || !isCopied(node)) continue;
        for (const auto& rename : renames) {
            AppendRenameReferences(working, node, rename.first, rename.second, copyPatches);
        }
    }
    for (auto& patch : copyPatches) patch.replaceStart -= span.startOffset;
    const auto rawSnippet = aero::XamlDomDocument::ApplyPatches(
        std::string_view(fullSrc).substr(span.startOffset, span.Length()), std::move(copyPatches));

    if (!xaml_ops::InsertChildAtIndexInPlace(working, parentAfter, insertIdx, rawSnippet, 2u, nullptr)) {
        return false;
    }

    const auto* parentPostInsert = working.GetElement(parentAfter);
    if (parentPostInsert && insertIdx < parentPostInsert->children.size()) {
        const std::int32_t dupId = parentPostInsert->children[insertIdx];
        if (canvasOffset) {
            const auto placeAxis = [&](float delta, const char* start, const char* end) {
                if (std::fabs(delta) < 0.001f) return true; // Preserve the untouched axis byte-for-byte.
                if (HasAuthoredExpression(working, dupId, start)) return false;
                const bool useEnd = !working.FindAttribute(dupId, start) &&
                    (working.FindAttribute(dupId, end) || HasAuthoredExpression(working, dupId, end));
                const char* key = useEnd ? end : start;
                float base = 0.0f;
                if (!ReadLayoutScalar(working, dupId, key, base)) return false;
                const float next = base + (useEnd ? -delta : delta);
                return std::isfinite(next) && working.SetAttributeInPlace(dupId, key, LayoutNumber(next));
            };
            if (!placeAxis(canvasOffset->x, "Canvas.Left", "Canvas.Right") ||
                !placeAxis(canvasOffset->y, "Canvas.Top", "Canvas.Bottom")) return false;
        } else if (effPTag == "Canvas") {
            float cl = 0.0f, ct = 0.0f;
            if (const auto v = working.GetAttributeValue(dupId, "Canvas.Left")) (void)TryParseFloat(*v, cl);
            if (const auto v = working.GetAttributeValue(dupId, "Canvas.Top")) (void)TryParseFloat(*v, ct);
            if (!HasAuthoredExpression(working, dupId, "Canvas.Left") &&
                !working.FindAttribute(dupId, "Canvas.Right") && !HasAuthoredExpression(working, dupId, "Canvas.Right")) {
                (void)working.SetAttributeInPlace(dupId, "Canvas.Left", FormatCompactNumber(cl + 12.0f), nullptr);
            }
            if (!HasAuthoredExpression(working, dupId, "Canvas.Top") &&
                !working.FindAttribute(dupId, "Canvas.Bottom") && !HasAuthoredExpression(working, dupId, "Canvas.Bottom")) {
                (void)working.SetAttributeInPlace(dupId, "Canvas.Top", FormatCompactNumber(ct + 12.0f), nullptr);
            }
        } else if (effPTag != "StackPanel" && effPTag != "WrapPanel" &&
                   !HasAuthoredExpression(working, dupId, "Margin")) {
            ParsedThickness m{};
            if (const auto v = working.GetAttributeValue(dupId, "Margin")) m = ParseThicknessAttr(*v);
            m.left += 12.0f;
            m.top += 12.0f;
            (void)working.SetAttributeInPlace(dupId, "Margin", FormatThickness(m), nullptr);
        }
    } else {
        return false;
    }

    if (!session_.ApplySourcePatchFromDesigner(working.SourceText(),
        canvasOffset ? "Duplicate and Move XAML Element" : "Duplicate XAML Element")) {
        return false;
    }
    if (const auto* updatedParent = session_.Dom().GetElement(parentAfter)) {
        if (insertIdx < updatedParent->children.size()) {
            SelectElement(updatedParent->children[insertIdx]);
        }
    }
    return true;
}

bool XamlDesignerController::ReorderSelectedElement(int siblingDelta) {
    if (siblingDelta == 0 || selectedElementId_ < 0 || selectedElementId_ == session_.Dom().RootElementId()) {
        return false;
    }
    aero::XamlDomDocument working = session_.Dom();
    const auto* el = working.GetElement(selectedElementId_);
    if (!el || el->parentId < 0) return false;
    const auto* parent = working.GetElement(el->parentId);
    if (!parent || parent->children.size() < 2u) return false;

    int curIdx = -1;
    for (std::size_t i = 0u; i < parent->children.size(); ++i) {
        if (parent->children[i] == selectedElementId_) {
            curIdx = static_cast<int>(i);
            break;
        }
    }
    if (curIdx < 0) return false;

    int nextIdx = curIdx + siblingDelta;
    while (nextIdx >= 0 && nextIdx < static_cast<int>(parent->children.size())) {
        const auto* sib = working.GetElement(parent->children[static_cast<std::size_t>(nextIdx)]);
        const std::string sibTag = sib ? (sib->localName.empty() ? sib->rawName : sib->localName) : "";
        if (!IsNonVisualXamlTag(sibTag)) {
            break;
        }
        nextIdx += (siblingDelta > 0 ? 1 : -1);
    }
    if (nextIdx < 0 || nextIdx >= static_cast<int>(parent->children.size()) || nextIdx == curIdx) {
        return false;
    }

    const std::string& src = working.SourceText();
    if (el->fullSpan.endOffset > src.size() || el->fullSpan.startOffset >= el->fullSpan.endOffset) {
        return false;
    }
    const std::string snippet = src.substr(el->fullSpan.startOffset, el->fullSpan.Length());
    const std::int32_t parentId = el->parentId;

    if (!working.RemoveElementInPlace(selectedElementId_, nullptr)) {
        return false;
    }
    if (!xaml_ops::InsertChildAtIndexInPlace(working, parentId, static_cast<std::size_t>(nextIdx), snippet, 2u, nullptr)) {
        return false;
    }
    if (!session_.ApplySourcePatchFromDesigner(working.SourceText(), "Reorder XAML Element")) {
        return false;
    }
    if (const auto* updatedParent = session_.Dom().GetElement(parentId)) {
        if (static_cast<std::size_t>(nextIdx) < updatedParent->children.size()) {
            SelectElement(updatedParent->children[static_cast<std::size_t>(nextIdx)]);
        }
    }
    return true;
}

bool XamlDesignerController::UnwrapSelectedContainer() {
    const auto& dom = session_.Dom();
    const auto* container = dom.GetElement(selectedElementId_);
    const auto* parent = container ? dom.GetElement(container->parentId) : nullptr;
    if (!container || !parent || container->children.empty() || container->isSelfClosing ||
        IsElementLocked(container->id) || IsElementLocked(parent->id) ||
        !TrimSv(container->innerText).empty() || HasAncestorReference(dom, *container)) return false;
    const auto containerId = container->id;
    const auto parentId = parent->id;
    const auto slot = std::find(parent->children.begin(), parent->children.end(), containerId);
    if (slot == parent->children.end()) return false;
    const auto index = static_cast<std::size_t>(slot - parent->children.begin());
    const auto& tag = container->localName;
    const auto& parentTag = parent->localName;
    const bool canvas = parentTag == "Canvas" && (tag == "Canvas" || tag == "Grid" || tag == "Border");
    const bool grid = parentTag == "Grid" && (tag == "Grid" || tag == "Border");
    const bool stack = parentTag == "StackPanel" && tag == "StackPanel";
    if (!canvas && !grid && !stack) return false;

    // Never remove a semantic owner (DataContext, namespace, resources,
    // attached actions, name, style, definitions, etc.) as an ungroup side effect.
    for (const auto& attr : container->attributes) {
        const auto& key = attr.rawName;
        if (canvas && (key == "Canvas.Left" || key == "Canvas.Top" || key == "Width" || key == "Height") &&
            !HasAuthoredExpression(dom, containerId, key)) continue;
        if (grid && (key == "Grid.Row" || key == "Grid.Column" || key == "Grid.RowSpan" || key == "Grid.ColumnSpan") &&
            !HasAuthoredExpression(dom, containerId, key)) continue;
        if (stack && (key == "Orientation" || key == "Spacing") &&
            !HasAuthoredExpression(dom, containerId, key) &&
            std::string_view(attr.value) == dom.GetAttributeValue(parentId, key).value_or("")) continue;
        return false;
    }

    float left = 0.0f, top = 0.0f;
    if (canvas && (!ReadLayoutScalar(dom, containerId, "Canvas.Left", left) ||
                   !ReadLayoutScalar(dom, containerId, "Canvas.Top", top))) return false;
    aero::XamlDomDocument working = dom;
    for (auto id : container->children) {
        const auto* child = dom.GetElement(id);
        if (!child || IsNonVisualXamlTag(child->localName) || IsElementLocked(id)) return false;
        if (canvas) {
            float x = 0.0f, y = 0.0f;
            for (const char* key : {"Canvas.Right", "Canvas.Bottom", "Style"}) {
                if (dom.FindAttribute(id, key) || HasAuthoredExpression(dom, id, key)) return false;
            }
            if (tag == "Canvas") {
                if (!ReadLayoutScalar(dom, id, "Canvas.Left", x) || !ReadLayoutScalar(dom, id, "Canvas.Top", y)) return false;
            } else {
                if (dom.GetAttributeValue(id, "HorizontalAlignment") != "Left" ||
                    dom.GetAttributeValue(id, "VerticalAlignment") != "Top" ||
                    HasAuthoredExpression(dom, id, "Margin") ||
                    dom.FindAttribute(id, "Canvas.Left") || dom.FindAttribute(id, "Canvas.Top")) return false;
                if (const auto margin = dom.GetAttributeValue(id, "Margin")) {
                    const std::string raw(*margin);
                    char* end = nullptr;
                    x = std::strtof(raw.c_str(), &end);
                    if (!end || end == raw.c_str() || *end++ != ',') return false;
                    const auto* yStart = end;
                    y = std::strtof(yStart, &end);
                    if (end == yStart || TrimSv(end) != ",0,0") return false;
                    if (!working.RemoveAttributeInPlace(id, "Margin")) return false;
                }
                if (!working.RemoveAttributeInPlace(id, "HorizontalAlignment") ||
                    !working.RemoveAttributeInPlace(id, "VerticalAlignment")) return false;
            }
            if (!std::isfinite(left + x) || !std::isfinite(top + y) ||
                !working.SetAttributeInPlace(id, "Canvas.Left", LayoutNumber(left + x)) ||
                !working.SetAttributeInPlace(id, "Canvas.Top", LayoutNumber(top + y))) return false;
        } else if (grid) {
            for (const char* key : {"Grid.Row", "Grid.Column", "Grid.RowSpan", "Grid.ColumnSpan"}) {
                if (dom.FindAttribute(id, key) || HasAuthoredExpression(dom, id, key)) return false;
                if (const auto value = dom.GetAttributeValue(containerId, key);
                    value && !working.SetAttributeInPlace(id, key, *value)) return false;
            }
        }
    }
    const auto* updatedContainer = working.GetElement(containerId);
    const auto& text = working.SourceText();
    const auto begin = updatedContainer->openTagSpan.endOffset;
    const auto end = updatedContainer->closeTagSpan.startOffset;
    const std::vector<aero::XamlTextPatch> patch{{updatedContainer->fullSpan.startOffset,
        updatedContainer->fullSpan.Length(), text.substr(begin, end - begin)}};
    if (!session_.ApplySourcePatchFromDesigner(aero::XamlDomDocument::ApplyPatches(text, patch),
        "Unwrap XAML Container")) return false;
    if (const auto* updated = session_.Dom().GetElement(parentId); updated && index < updated->children.size()) {
        SelectElement(updated->children[index]);
    }
    return true;
}

XamlValueSourceKind XamlDesignerController::ClassifyPropertySource(
    std::int32_t elementId,
    std::string_view attrName) const noexcept {
    const auto& dom = session_.Dom();
    const std::string elName = GetElementNameAttr(dom, elementId);
    if (!elName.empty()) {
        const auto scopeId = xaml_ops::NameScopeOf(dom, elementId);
        for (const auto& node : dom.Elements()) {
            const std::string tag = node.localName.empty() ? node.rawName : node.localName;
            if (tag.find("Animation") != std::string::npos || tag == "Setter") {
                if (xaml_ops::NameScopeOf(dom, node.id) != scopeId) continue;
                const auto tn = dom.GetAttributeValue(node.id, "Storyboard.TargetName");
                const auto tp = dom.GetAttributeValue(node.id, "Storyboard.TargetProperty");
                if (tn.has_value() && *tn == elName && tp.has_value() && tp->find(attrName) != std::string_view::npos) {
                    return XamlValueSourceKind::AnimatedOrVsm;
                }
                const auto stn = dom.GetAttributeValue(node.id, "TargetName");
                const auto sp = dom.GetAttributeValue(node.id, "Property");
                if (stn.has_value() && *stn == elName && sp.has_value() && *sp == attrName) {
                    return XamlValueSourceKind::AnimatedOrVsm;
                }
            }
        }
    }

    const auto valOpt = dom.GetAttributeValue(elementId, attrName);
    if (!valOpt.has_value()) {
        return XamlValueSourceKind::DefaultInherited;
    }
    const std::string_view v = TrimSv(*valOpt);
    if (v.size() >= 2u && v.front() == '{' && v.back() == '}') {
        const std::string low = ToLowerCopy(v.substr(1u, v.size() - 2u));
        const std::string_view inner = TrimSv(low);
        if (inner.rfind("templatebinding", 0) == 0) {
            return XamlValueSourceKind::TemplateBinding;
        }
        if (inner.rfind("binding", 0) == 0 || inner.rfind("x:bind", 0) == 0 || inner.rfind("multibinding", 0) == 0) {
            return XamlValueSourceKind::DataBinding;
        }
        if (inner.rfind("staticresource", 0) == 0 || inner.rfind("dynamicresource", 0) == 0 ||
            inner.rfind("aero:loc", 0) == 0 || inner.rfind("noesis:loc", 0) == 0) {
            return XamlValueSourceKind::ResourceRef;
        }
    }
    return XamlValueSourceKind::LocalValue;
}

std::optional<XamlFlowInsertSlot> XamlDesignerController::ComputeFlowInsertSlot(
    std::int32_t parentId,
    float localX,
    float localY,
    std::int32_t movingElementId) const {
    const auto& dom = session_.Dom();
    const auto* parent = dom.GetElement(parentId);
    if (!parent) {
        return std::nullopt;
    }
    const std::string pTag = parent->localName.empty() ? parent->rawName : parent->localName;
    if (pTag != "StackPanel" && pTag != "WrapPanel") {
        return std::nullopt;
    }

    bool horiz = (pTag == "WrapPanel");
    if (const auto ori = dom.GetAttributeValue(parentId, "Orientation")) {
        const std::string lowOri = ToLowerCopy(TrimSv(*ori));
        if (pTag == "StackPanel") {
            horiz = (lowOri == "horizontal");
        } else {
            horiz = (lowOri != "vertical");
        }
    }

    const DesignerElementBounds* pb = FindElementBounds(parentId);
    const float px = pb ? pb->x : 0.0f;
    const float py = pb ? pb->y : 0.0f;
    const float pw = pb && pb->width > 4.0f ? pb->width : 200.0f;
    const float ph = pb && pb->height > 4.0f ? pb->height : 80.0f;

    struct SiblingEntry {
        std::int32_t elemId = -1;
        int postRemoveDomIdx = 0;
        const DesignerElementBounds* bounds = nullptr;
    };
    std::vector<SiblingEntry> sibs;
    int postDomIdx = 0;
    for (const std::int32_t cid : parent->children) {
        if (cid == movingElementId) {
            continue;
        }
        const auto* ch = dom.GetElement(cid);
        const std::string cTag = ch ? (ch->localName.empty() ? ch->rawName : ch->localName) : "";
        if (ch && !IsNonVisualXamlTag(cTag)) {
            sibs.push_back(SiblingEntry{cid, postDomIdx, FindElementBounds(cid)});
        }
        ++postDomIdx;
    }
    const int endPostDomIdx = postDomIdx;

    XamlFlowInsertSlot out{};
    out.parentId = parentId;
    out.horizontal = horiz;
    out.indicatorStart = horiz ? (py + 3.0f) : (px + 3.0f);
    out.indicatorEnd = horiz ? (py + ph - 3.0f) : (px + pw - 3.0f);

    if (sibs.empty()) {
        out.domInsertIndex = endPostDomIdx;
        out.visualSlotIndex = 0;
        out.indicatorPos = horiz ? (px + 6.0f) : (py + 6.0f);
        return out;
    }

    const bool isWrap = (pTag == "WrapPanel");
    for (std::size_t i = 0u; i < sibs.size(); ++i) {
        const DesignerElementBounds* b = sibs[i].bounds;
        if (!b) continue;
        bool beforeThis = false;
        if (isWrap) {
            if (horiz) {
                beforeThis = (localY < b->y - 2.0f) ||
                             (localY <= b->y + b->height + 2.0f && localX < b->x + b->width * 0.5f);
            } else {
                beforeThis = (localX < b->x - 2.0f) ||
                             (localX <= b->x + b->width + 2.0f && localY < b->y + b->height * 0.5f);
            }
        } else {
            beforeThis = horiz ? (localX < b->x + b->width * 0.5f)
                               : (localY < b->y + b->height * 0.5f);
        }

        if (beforeThis) {
            out.domInsertIndex = sibs[i].postRemoveDomIdx;
            out.visualSlotIndex = static_cast<int>(i);
            if (horiz) {
                out.indicatorStart = b->y;
                out.indicatorEnd = b->y + b->height;
                if (i > 0u && sibs[i - 1u].bounds &&
                    std::fabs(sibs[i - 1u].bounds->y - b->y) < std::max(8.0f, b->height * 0.6f)) {
                    const float prevEnd = sibs[i - 1u].bounds->x + sibs[i - 1u].bounds->width;
                    out.indicatorPos = (prevEnd + b->x) * 0.5f;
                } else {
                    out.indicatorPos = std::max(px + 2.0f, b->x - 3.0f);
                }
            } else {
                out.indicatorStart = b->x;
                out.indicatorEnd = b->x + b->width;
                if (i > 0u && sibs[i - 1u].bounds &&
                    std::fabs(sibs[i - 1u].bounds->x - b->x) < std::max(8.0f, b->width * 0.6f)) {
                    const float prevEnd = sibs[i - 1u].bounds->y + sibs[i - 1u].bounds->height;
                    out.indicatorPos = (prevEnd + b->y) * 0.5f;
                } else {
                    out.indicatorPos = std::max(py + 2.0f, b->y - 3.0f);
                }
            }
            return out;
        }
    }

    out.domInsertIndex = endPostDomIdx;
    out.visualSlotIndex = static_cast<int>(sibs.size());
    if (const DesignerElementBounds* lastB = sibs.back().bounds) {
        if (horiz) {
            out.indicatorStart = lastB->y;
            out.indicatorEnd = lastB->y + lastB->height;
            out.indicatorPos = lastB->x + lastB->width + 3.0f;
        } else {
            out.indicatorStart = lastB->x;
            out.indicatorEnd = lastB->x + lastB->width;
            out.indicatorPos = lastB->y + lastB->height + 3.0f;
        }
    } else {
        out.indicatorPos = horiz ? (px + pw - 4.0f) : (py + ph - 4.0f);
    }
    return out;
}

bool XamlDesignerController::ReorderElementToIndex(
    std::int32_t elementId,
    int targetChildIndex,
    std::string mergeKey) {
    if (elementId < 0 || IsElementLocked(elementId) || elementId == session_.Dom().RootElementId()) {
        return false;
    }
    aero::XamlDomDocument working = session_.Dom();
    const auto* el = working.GetElement(elementId);
    if (!el || el->parentId < 0) {
        return false;
    }
    const std::int32_t parentId = el->parentId;
    const auto* parent = working.GetElement(parentId);
    if (!parent || parent->children.size() < 2u) {
        return false;
    }

    const int maxPostIdx = static_cast<int>(parent->children.size()) - 1;
    const int clampedIdx = std::clamp(targetChildIndex, 0, maxPostIdx);
    if (!xaml_ops::ReorderChildElementInPlace(
            working, elementId, static_cast<std::size_t>(clampedIdx), 4u, nullptr)) {
        return false;
    }

    if (!session_.ApplySourcePatchFromDesigner(working.SourceText(), "Reorder Flow Element", std::move(mergeKey))) {
        return false;
    }
    if (const auto* updatedParent = session_.Dom().GetElement(parentId)) {
        const std::size_t idx = static_cast<std::size_t>(clampedIdx);
        if (idx < updatedParent->children.size()) {
            SelectElement(updatedParent->children[idx]);
        }
    }
    return true;
}

bool XamlDesignerController::SetGridTrackSpec(
    std::int32_t gridElementId,
    bool isColumn,
    int trackIndex,
    std::string_view rawSpec,
    float canvasW,
    float canvasH) {
    const std::string specStr(TrimSv(rawSpec));
    if (specStr.empty()) {
        return false;
    }
    const auto tracks = InspectGridTracks(gridElementId, canvasW, canvasH);
    const std::string sizeAttr = isColumn ? "Width" : "Height";
    for (const auto& tr : tracks) {
        if (tr.isColumn != isColumn || tr.index != trackIndex) continue;
        if (tr.defElementId < 0) {
            const std::string propTag = isColumn ? "Grid.ColumnDefinitions" : "Grid.RowDefinitions";
            const std::string defTag = isColumn ? "ColumnDefinition" : "RowDefinition";
            const std::string block =
                "<" + propTag + ">\n"
                "        <" + defTag + " " + sizeAttr + "=\"" + specStr + "\"/>\n"
                "    </" + propTag + ">";
            return session_.InsertChildAtIndexFromDesigner(gridElementId, 0u, block);
        }
        return session_.SetAttributeFromDesigner(tr.defElementId, sizeAttr, specStr);
    }
    return false;
}

bool XamlDesignerController::AppendGridTrack(
    std::int32_t gridElementId,
    bool isColumn,
    std::string_view rawSpec) {
    const auto& dom = session_.Dom();
    const auto* gridEl = dom.GetElement(gridElementId);
    if (!gridEl) return false;
    const std::string gTag = gridEl->localName.empty() ? gridEl->rawName : gridEl->localName;
    if (gTag != "Grid") return false;

    std::string specStr(TrimSv(rawSpec));
    if (specStr.empty()) specStr = "1*";

    const std::string propTag = isColumn ? "Grid.ColumnDefinitions" : "Grid.RowDefinitions";
    const std::string defTag = isColumn ? "ColumnDefinition" : "RowDefinition";
    const std::string sizeAttr = isColumn ? "Width" : "Height";

    for (const std::int32_t cid : gridEl->children) {
        const auto* ch = dom.GetElement(cid);
        if (!ch) continue;
        const std::string cName = ch->localName.empty() ? ch->rawName : ch->localName;
        if (cName == propTag || ch->rawName == propTag) {
            const std::string defLine = "<" + defTag + " " + sizeAttr + "=\"" + specStr + "\"/>";
            return session_.InsertChildAtIndexFromDesigner(cid, ch->children.size(), defLine);
        }
    }

    const std::string block =
        "<" + propTag + ">\n"
        "        <" + defTag + " " + sizeAttr + "=\"1*\"/>\n"
        "        <" + defTag + " " + sizeAttr + "=\"" + specStr + "\"/>\n"
        "    </" + propTag + ">";
    return session_.InsertChildAtIndexFromDesigner(gridElementId, 0u, block);
}

bool XamlDesignerController::ResizeGridTrack(
    std::int32_t gridElementId,
    bool isColumn,
    int trackIndex,
    float newLengthPx,
    float canvasW,
    float canvasH,
    std::string mergeKey) {
    // Sentinel support: -1 -> Auto, -2 -> 1*
    if (newLengthPx <= -1.5f) {
        return SetGridTrackSpec(gridElementId, isColumn, trackIndex, "1*", canvasW, canvasH);
    }
    if (newLengthPx <= -0.5f) {
        return SetGridTrackSpec(gridElementId, isColumn, trackIndex, "Auto", canvasW, canvasH);
    }

    const auto allTracks = InspectGridTracks(gridElementId, canvasW, canvasH);
    std::vector<XamlGridTrackInfo> axis;
    for (const auto& tr : allTracks) {
        if (tr.isColumn == isColumn) {
            axis.push_back(tr);
        }
    }
    if (trackIndex < 0 || static_cast<std::size_t>(trackIndex) >= axis.size()) {
        return false;
    }

    const std::string sizeAttr = isColumn ? "Width" : "Height";
    const float clampedLen = std::max(12.0f, newLengthPx);
    const XamlGridTrackInfo& target = axis[static_cast<std::size_t>(trackIndex)];

    if (target.defElementId < 0) {
        const std::string propTag = isColumn ? "Grid.ColumnDefinitions" : "Grid.RowDefinitions";
        const std::string defTag = isColumn ? "ColumnDefinition" : "RowDefinition";
        const std::string block =
            "<" + propTag + ">\n"
            "        <" + defTag + " " + sizeAttr + "=\"" + FormatCompactNumber(std::round(clampedLen)) + "\"/>\n"
            "        <" + defTag + " " + sizeAttr + "=\"1*\"/>\n"
            "    </" + propTag + ">";
        return session_.InsertChildAtIndexFromDesigner(gridElementId, 0u, block, std::move(mergeKey));
    }

    auto parseStarWeight = [](std::string_view spec) -> float {
        const std::string_view trimmed = TrimSv(spec);
        if (trimmed.empty() || trimmed.back() != '*') return -1.0f;
        const std::string_view numPart = TrimSv(trimmed.substr(0u, trimmed.size() - 1u));
        if (numPart.empty()) return 1.0f;
        float w = 1.0f;
        return (TryParseFloat(numPart, w) && w > 0.001f) ? w : 1.0f;
    };

    aero::XamlDomDocument working = session_.Dom();
    const float targetStar = parseStarWeight(target.rawSpec);

    if (targetStar > 0.0f) {
        // Proportional * redistribution with nearest * partner (preferring immediate right/bottom neighbor)
        int partnerIdx = -1;
        for (std::size_t i = static_cast<std::size_t>(trackIndex) + 1u; i < axis.size(); ++i) {
            if (axis[i].defElementId >= 0 && parseStarWeight(axis[i].rawSpec) > 0.0f) {
                partnerIdx = static_cast<int>(i);
                break;
            }
        }
        if (partnerIdx < 0) {
            for (int i = trackIndex - 1; i >= 0; --i) {
                if (axis[static_cast<std::size_t>(i)].defElementId >= 0 &&
                    parseStarWeight(axis[static_cast<std::size_t>(i)].rawSpec) > 0.0f) {
                    partnerIdx = i;
                    break;
                }
            }
        }

        if (partnerIdx >= 0) {
            const XamlGridTrackInfo& partner = axis[static_cast<std::size_t>(partnerIdx)];
            const float partnerStar = std::max(0.05f, parseStarWeight(partner.rawSpec));
            const float pairPx = std::max(24.0f, target.lengthPx + partner.lengthPx);
            const float pairStar = std::max(0.2f, targetStar + partnerStar);
            const float boundedTargetPx = std::clamp(clampedLen, 12.0f, std::max(12.0f, pairPx - 12.0f));
            const float newStarA = std::max(0.05f, pairStar * (boundedTargetPx / pairPx));
            const float newStarB = std::max(0.05f, pairStar - newStarA);
            (void)working.SetAttributeInPlace(
                target.defElementId, sizeAttr, FormatCompactNumber(newStarA) + "*", nullptr);
            (void)working.SetAttributeInPlace(
                partner.defElementId, sizeAttr, FormatCompactNumber(newStarB) + "*", nullptr);
            return session_.ApplySourcePatchFromDesigner(
                working.SourceText(), "Resize Proportional Grid Track", std::move(mergeKey));
        }

        // Single * track followed by a px track -> adjust adjacent px track inversely or convert to px
        if (static_cast<std::size_t>(trackIndex + 1) < axis.size()) {
            const XamlGridTrackInfo& nextTr = axis[static_cast<std::size_t>(trackIndex + 1)];
            if (nextTr.defElementId >= 0 && ToLowerCopy(nextTr.rawSpec) != "auto" &&
                parseStarWeight(nextTr.rawSpec) < 0.0f) {
                const float delta = clampedLen - target.lengthPx;
                const float nextPx = std::max(12.0f, std::round(nextTr.lengthPx - delta));
                return session_.SetAttributeFromDesigner(
                    nextTr.defElementId, sizeAttr, FormatCompactNumber(nextPx), std::move(mergeKey));
            }
        }
    } else if (static_cast<std::size_t>(trackIndex + 1) < axis.size()) {
        // Fixed px / Auto track: if immediate neighbor is also fixed px, balance the shared divider
        const XamlGridTrackInfo& nextTr = axis[static_cast<std::size_t>(trackIndex + 1)];
        float dummyPx = 0.0f;
        if (nextTr.defElementId >= 0 && parseStarWeight(nextTr.rawSpec) < 0.0f &&
            ToLowerCopy(nextTr.rawSpec) != "auto" && TryParseFloat(nextTr.rawSpec, dummyPx)) {
            const float pairPx = std::max(24.0f, target.lengthPx + nextTr.lengthPx);
            const float boundedA = std::clamp(std::round(clampedLen), 12.0f, std::max(12.0f, pairPx - 12.0f));
            const float boundedB = std::max(12.0f, std::round(pairPx - boundedA));
            (void)working.SetAttributeInPlace(
                target.defElementId, sizeAttr, FormatCompactNumber(boundedA), nullptr);
            (void)working.SetAttributeInPlace(
                nextTr.defElementId, sizeAttr, FormatCompactNumber(boundedB), nullptr);
            return session_.ApplySourcePatchFromDesigner(
                working.SourceText(), "Resize Grid Track", std::move(mergeKey));
        }
    }

    return session_.SetAttributeFromDesigner(
        target.defElementId, sizeAttr, FormatCompactNumber(std::round(clampedLen)), std::move(mergeKey));
}

bool XamlDesignerController::DeleteGridTrack(
    std::int32_t gridElementId,
    bool isColumn,
    int trackIndex) {
    const auto& dom = session_.Dom();
    const auto* gridEl = dom.GetElement(gridElementId);
    if (!gridEl || trackIndex < 0) {
        return false;
    }
    const std::string gTag = gridEl->localName.empty() ? gridEl->rawName : gridEl->localName;
    if (gTag != "Grid") {
        return false;
    }

    const auto allTracks = InspectGridTracks(gridElementId, 800.0f, 600.0f);
    std::vector<XamlGridTrackInfo> axis;
    for (const auto& tr : allTracks) {
        if (tr.isColumn == isColumn) {
            axis.push_back(tr);
        }
    }
    if (static_cast<std::size_t>(trackIndex) >= axis.size()) {
        return false;
    }
    const std::int32_t defId = axis[static_cast<std::size_t>(trackIndex)].defElementId;
    if (defId < 0) {
        return false;
    }

    aero::XamlDomDocument working = dom;
    const std::string idxAttr = isColumn ? "Grid.Column" : "Grid.Row";
    const std::string spanAttr = isColumn ? "Grid.ColumnSpan" : "Grid.RowSpan";
    const int remainingCount = std::max(1, static_cast<int>(axis.size()) - 1);

    // Update child Grid.Row / Grid.Column and Span indices before removing the track definition
    if (const auto* wGrid = working.GetElement(gridElementId)) {
        const std::vector<std::int32_t> childrenCopy = wGrid->children;
        for (const std::int32_t cid : childrenCopy) {
            const auto* ch = working.GetElement(cid);
            if (!ch) continue;
            const std::string cTag = ch->localName.empty() ? ch->rawName : ch->localName;
            if (IsNonVisualXamlTag(cTag)) continue;

            int curIdx = 0;
            int curSpan = 1;
            float tmpF = 0.0f;
            const bool hadIdxAttr = working.GetAttributeValue(cid, idxAttr).has_value();
            const bool hadSpanAttr = working.GetAttributeValue(cid, spanAttr).has_value();
            if (const auto iv = working.GetAttributeValue(cid, idxAttr); iv && TryParseFloat(*iv, tmpF)) {
                curIdx = std::max(0, static_cast<int>(tmpF));
            }
            if (const auto sv = working.GetAttributeValue(cid, spanAttr); sv && TryParseFloat(*sv, tmpF)) {
                curSpan = std::max(1, static_cast<int>(tmpF));
            }

            int nextIdx = curIdx;
            int nextSpan = curSpan;
            if (curIdx > trackIndex) {
                nextIdx = curIdx - 1;
            } else if (curIdx == trackIndex) {
                nextIdx = std::min(curIdx, remainingCount - 1);
                if (curSpan > 1) {
                    nextSpan = curSpan - 1;
                }
            } else if (curIdx < trackIndex && curIdx + curSpan > trackIndex) {
                nextSpan = std::max(1, curSpan - 1);
            }

            if (nextIdx != curIdx) {
                if (nextIdx <= 0) {
                    if (hadIdxAttr) (void)working.RemoveAttributeInPlace(cid, idxAttr, nullptr);
                } else {
                    (void)working.SetAttributeInPlace(cid, idxAttr, std::to_string(nextIdx), nullptr);
                }
            }
            if (nextSpan != curSpan) {
                if (nextSpan <= 1) {
                    if (hadSpanAttr) (void)working.RemoveAttributeInPlace(cid, spanAttr, nullptr);
                } else {
                    (void)working.SetAttributeInPlace(cid, spanAttr, std::to_string(nextSpan), nullptr);
                }
            }
        }
    }

    // Re-locate definition container & definition element in `working`
    const std::string propSuffix = isColumn ? ".ColumnDefinitions" : ".RowDefinitions";
    const std::string defTag = isColumn ? "ColumnDefinition" : "RowDefinition";
    std::int32_t defsContainerId = -1;
    std::vector<std::int32_t> defIds;
    if (const auto* wGrid2 = working.GetElement(gridElementId)) {
        for (const std::int32_t cid : wGrid2->children) {
            const auto* ch = working.GetElement(cid);
            if (!ch) continue;
            if (ch->rawName.size() >= propSuffix.size() &&
                ch->rawName.compare(ch->rawName.size() - propSuffix.size(), propSuffix.size(), propSuffix) == 0) {
                defsContainerId = cid;
                for (const std::int32_t did : ch->children) {
                    if (const auto* dEl = working.GetElement(did)) {
                        const std::string dt = dEl->localName.empty() ? dEl->rawName : dEl->localName;
                        if (dt == defTag) defIds.push_back(did);
                    }
                }
                break;
            }
        }
    }
    if (defsContainerId < 0 || static_cast<std::size_t>(trackIndex) >= defIds.size()) {
        return false;
    }

    if (defIds.size() <= 1u) {
        if (!working.RemoveElementInPlace(defsContainerId, nullptr)) {
            return false;
        }
    } else {
        if (!working.RemoveElementInPlace(defIds[static_cast<std::size_t>(trackIndex)], nullptr)) {
            return false;
        }
    }

    return session_.ApplySourcePatchFromDesigner(
        working.SourceText(), isColumn ? "Delete Grid Column" : "Delete Grid Row");
}

bool XamlDesignerController::MoveElementToGridCell(
    std::int32_t elemId,
    float localX,
    float localY,
    float canvasW,
    float canvasH,
    std::string mergeKey) {
    if (elemId < 0 || IsElementLocked(elemId)) {
        return false;
    }
    const auto& dom = session_.Dom();
    const auto* el = dom.GetElement(elemId);
    if (!el || el->parentId < 0) {
        return false;
    }
    const auto* gridEl = dom.GetElement(el->parentId);
    if (!gridEl) {
        return false;
    }
    const std::string gTag = gridEl->localName.empty() ? gridEl->rawName : gridEl->localName;
    if (gTag != "Grid") {
        return false;
    }

    for (const char* key : {"Grid.Row", "Grid.Column", "Margin", "HorizontalAlignment", "VerticalAlignment"}) {
        if (HasAuthoredExpression(dom, elemId, key)) return false;
    }
    const DesignerElementBounds* gb = FindElementBounds(el->parentId);
    const float gx = gb ? gb->x : 0.0f;
    const float gy = gb ? gb->y : 0.0f;
    const float relX = std::max(0.0f, localX - gx);
    const float relY = std::max(0.0f, localY - gy);

    const auto tracks = InspectGridTracks(el->parentId, canvasW, canvasH);
    int targetCol = 0;
    int targetRow = 0;
    float colStartPx = 0.0f;
    float rowStartPx = 0.0f;
    bool matchedCol = false;
    bool matchedRow = false;
    int lastCol = 0;
    int lastRow = 0;
    float lastColStart = 0.0f;
    float lastRowStart = 0.0f;

    for (const auto& tr : tracks) {
        if (tr.isColumn) {
            lastCol = tr.index;
            lastColStart = tr.startPx;
            if (!matchedCol && relX <= tr.startPx + tr.lengthPx) {
                targetCol = tr.index;
                colStartPx = tr.startPx;
                matchedCol = true;
            }
        } else {
            lastRow = tr.index;
            lastRowStart = tr.startPx;
            if (!matchedRow && relY <= tr.startPx + tr.lengthPx) {
                targetRow = tr.index;
                rowStartPx = tr.startPx;
                matchedRow = true;
            }
        }
    }
    if (!matchedCol) {
        targetCol = lastCol;
        colStartPx = lastColStart;
    }
    if (!matchedRow) {
        targetRow = lastRow;
        rowStartPx = lastRowStart;
    }

    float cellRelX = std::max(0.0f, std::round(relX - colStartPx));
    float cellRelY = std::max(0.0f, std::round(relY - rowStartPx));
    if (snapGridStep_ >= 1.0f) {
        cellRelX = std::round(cellRelX / snapGridStep_) * snapGridStep_;
        cellRelY = std::round(cellRelY / snapGridStep_) * snapGridStep_;
    }

    aero::XamlDomDocument working = dom;
    if (targetRow > 0) {
        (void)working.SetAttributeInPlace(elemId, "Grid.Row", std::to_string(targetRow), nullptr);
    } else if (working.GetAttributeValue(elemId, "Grid.Row").has_value()) {
        (void)working.RemoveAttributeInPlace(elemId, "Grid.Row", nullptr);
    }

    if (targetCol > 0) {
        (void)working.SetAttributeInPlace(elemId, "Grid.Column", std::to_string(targetCol), nullptr);
    } else if (working.GetAttributeValue(elemId, "Grid.Column").has_value()) {
        (void)working.RemoveAttributeInPlace(elemId, "Grid.Column", nullptr);
    }

    ParsedThickness m{};
    if (const auto mAttr = working.GetAttributeValue(elemId, "Margin")) {
        m = ParseThicknessAttr(*mAttr);
    }
    m.left = cellRelX;
    m.top = cellRelY;
    if (!working.GetAttributeValue(elemId, "HorizontalAlignment").has_value()) {
        (void)working.SetAttributeInPlace(elemId, "HorizontalAlignment", "Left", nullptr);
    }
    if (!working.GetAttributeValue(elemId, "VerticalAlignment").has_value()) {
        (void)working.SetAttributeInPlace(elemId, "VerticalAlignment", "Top", nullptr);
    }
    (void)working.SetAttributeInPlace(elemId, "Margin", FormatThickness(m), nullptr);

    return session_.ApplySourcePatchFromDesigner(
        working.SourceText(), "Move Element to Grid Cell", std::move(mergeKey));
}

bool XamlDesignerController::GetElementRotationAndPivot(
    std::int32_t elemId,
    float& outAngleDeg,
    float& outPivotNormX,
    float& outPivotNormY) const noexcept {
    outAngleDeg = 0.0f;
    outPivotNormX = 0.5f;
    outPivotNormY = 0.5f;
    const auto& dom = session_.Dom();
    const auto* el = dom.GetElement(elemId);
    if (!el) {
        return false;
    }

    if (const auto rto = dom.GetAttributeValue(elemId, "RenderTransformOrigin")) {
        const std::string_view sv = TrimSv(*rto);
        const std::size_t sep = sv.find_first_of(", ");
        if (sep != std::string_view::npos) {
            float px = 0.5f;
            float py = 0.5f;
            if (TryParseFloat(sv.substr(0u, sep), px)) outPivotNormX = std::clamp(px, 0.0f, 1.0f);
            std::size_t p2 = sep + 1u;
            while (p2 < sv.size() && (sv[p2] == ',' || sv[p2] == ' ')) ++p2;
            if (TryParseFloat(sv.substr(p2), py)) outPivotNormY = std::clamp(py, 0.0f, 1.0f);
        }
    }

    // Existing runtime transforms without an explicit origin use (0, 0).
    // A new design transform defaults to the canvas handle's center instead.
    if (!dom.FindAttribute(elemId, "RenderTransformOrigin") &&
        (dom.FindAttribute(elemId, "RenderTransform") || HasAuthoredExpression(dom, elemId, "RenderTransform"))) {
        outPivotNormX = outPivotNormY = 0.0f;
    }

    // Check inline RenderTransform="rotate(deg)" fallback as well as <Tag.RenderTransform>
    if (const auto rtAttr = dom.GetAttributeValue(elemId, "RenderTransform")) {
        const std::string low = ToLowerCopy(*rtAttr);
        const std::size_t pos = low.find("rotate(");
        if (pos != std::string::npos) {
            const std::size_t end = low.find(')', pos + 7u);
            if (end != std::string::npos) {
                float deg = 0.0f;
                if (TryParseFloat(std::string_view(low).substr(pos + 7u, end - (pos + 7u)), deg)) {
                    outAngleDeg = deg;
                }
            }
        }
    }

    const std::string propSuffix = ".RenderTransform";
    for (const std::int32_t cid : el->children) {
        const auto* ch = dom.GetElement(cid);
        if (!ch) continue;
        if (ch->rawName.size() >= propSuffix.size() &&
            ch->rawName.compare(ch->rawName.size() - propSuffix.size(), propSuffix.size(), propSuffix) == 0) {
            for (const std::int32_t tid : ch->children) {
                const auto* tEl = dom.GetElement(tid);
                if (!tEl) continue;
                const std::string tTag = tEl->localName.empty() ? tEl->rawName : tEl->localName;
                if (tTag == "RotateTransform") {
                    if (const auto av = dom.GetAttributeValue(tid, "Angle")) {
                        (void)TryParseFloat(*av, outAngleDeg);
                    }
                } else if (tTag == "TransformGroup") {
                    for (const std::int32_t gcid : TransformGroupChildren(dom, tEl)->children) {
                        if (const auto* gEl = dom.GetElement(gcid)) {
                            const std::string gTag = gEl->localName.empty() ? gEl->rawName : gEl->localName;
                            if (gTag == "RotateTransform") {
                                if (const auto av = dom.GetAttributeValue(gcid, "Angle")) {
                                    (void)TryParseFloat(*av, outAngleDeg);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return true;
}

bool XamlDesignerController::SetElementRotationAndPivot(
    std::int32_t elemId,
    float angleDeg,
    float pivotNormX,
    float pivotNormY,
    std::string mergeKey) {
    XamlElementTransform2D transform;
    if (!GetElementTransform2D(elemId, transform)) return false;
    transform.angleDeg = angleDeg;
    transform.pivotX = pivotNormX;
    transform.pivotY = pivotNormY;
    return SetElementTransform2D(elemId, transform, std::move(mergeKey));
}

bool XamlDesignerController::GetElementTransform2D(
    std::int32_t elemId,
    XamlElementTransform2D& outTransform) const noexcept {
    outTransform = XamlElementTransform2D{};
    const auto& dom = session_.Dom();
    const auto* el = dom.GetElement(elemId);
    if (!el) return false;

    (void)GetElementRotationAndPivot(
        elemId, outTransform.angleDeg, outTransform.pivotX, outTransform.pivotY);

    auto inspectTransformNode = [&](std::int32_t tid) {
        const auto* tEl = dom.GetElement(tid);
        if (!tEl) return;
        const std::string tTag = tEl->localName.empty() ? tEl->rawName : tEl->localName;
        if (tTag == "TranslateTransform") {
            if (const auto xv = dom.GetAttributeValue(tid, "X")) (void)TryParseFloat(*xv, outTransform.translateX);
            if (const auto yv = dom.GetAttributeValue(tid, "Y")) (void)TryParseFloat(*yv, outTransform.translateY);
        } else if (tTag == "ScaleTransform") {
            if (const auto sx = dom.GetAttributeValue(tid, "ScaleX")) (void)TryParseFloat(*sx, outTransform.scaleX);
            if (const auto sy = dom.GetAttributeValue(tid, "ScaleY")) (void)TryParseFloat(*sy, outTransform.scaleY);
        } else if (tTag == "SkewTransform") {
            if (const auto ax = dom.GetAttributeValue(tid, "AngleX")) (void)TryParseFloat(*ax, outTransform.skewX);
            if (const auto ay = dom.GetAttributeValue(tid, "AngleY")) (void)TryParseFloat(*ay, outTransform.skewY);
        } else if (tTag == "RotateTransform") {
            if (const auto av = dom.GetAttributeValue(tid, "Angle")) (void)TryParseFloat(*av, outTransform.angleDeg);
        }
    };

    const std::string propSuffix = ".RenderTransform";
    for (const std::int32_t cid : el->children) {
        const auto* ch = dom.GetElement(cid);
        if (!ch) continue;
        if (ch->rawName.size() >= propSuffix.size() &&
            ch->rawName.compare(ch->rawName.size() - propSuffix.size(), propSuffix.size(), propSuffix) == 0) {
            for (const std::int32_t tid : ch->children) {
                const auto* tEl = dom.GetElement(tid);
                if (!tEl) continue;
                const std::string tTag = tEl->localName.empty() ? tEl->rawName : tEl->localName;
                if (tTag == "TransformGroup") {
                    for (const std::int32_t gcid : TransformGroupChildren(dom, tEl)->children) {
                        inspectTransformNode(gcid);
                    }
                } else {
                    inspectTransformNode(tid);
                }
            }
        }
    }
    return true;
}

bool XamlDesignerController::SetElementTransform2D(
    std::int32_t elemId,
    const XamlElementTransform2D& transform,
    std::string mergeKey) {
    if (elemId < 0 || IsElementLocked(elemId)) return false;
    const auto& dom = session_.Dom();
    const auto* node = dom.GetElement(elemId);
    if (!node) return false;
    XamlElementTransform2D prior;
    if (!GetElementTransform2D(elemId, prior)) return false;

    struct Field { const char* name; float before; float after; };
    struct Kind { const char* tag; Field a; Field b; };
    const Kind changes[] = {
        {"ScaleTransform", {"ScaleX", prior.scaleX, transform.scaleX}, {"ScaleY", prior.scaleY, transform.scaleY}},
        {"SkewTransform", {"AngleX", prior.skewX, transform.skewX}, {"AngleY", prior.skewY, transform.skewY}},
        {"RotateTransform", {"Angle", prior.angleDeg, transform.angleDeg}, {nullptr, 0.0f, 0.0f}},
        {"TranslateTransform", {"X", prior.translateX, transform.translateX}, {"Y", prior.translateY, transform.translateY}},
    };
    const auto differs = [](const Field& f) { return f.name && std::fabs(f.after - f.before) > 1e-3f; };
    const std::string propName = node->rawName + ".RenderTransform";
    const aero::XamlDomElement* property = nullptr;
    for (auto id : node->children) {
        if (const auto* child = dom.GetElement(id); child && child->localName == node->localName + ".RenderTransform") {
            if (property) return false;
            property = child;
        }
    }
    const auto* root = property && property->children.size() == 1u ? dom.GetElement(property->children.front()) : nullptr;
    const bool group = root && root->localName == "TransformGroup";
    const auto* list = group ? TransformGroupChildren(dom, root) : property;

    aero::XamlDomDocument working = dom;
    std::string additions;
    for (const auto& kind : changes) {
        if (!differs(kind.a) && !differs(kind.b)) continue;
        if (dom.FindAttribute(elemId, "RenderTransform") || (property && !root)) return false;
        std::int32_t target = -1;
        if (list) {
            for (auto id : list->children) {
                if (const auto* child = dom.GetElement(id); child && child->localName == kind.tag) {
                    if (target >= 0) return false; // No unique component for the handle.
                    target = id;
                }
            }
        }
        const auto set = [&](const Field& f) {
            if (!differs(f)) return true;
            if (!std::isfinite(f.after)) return false;
            if (target >= 0) {
                return !HasAuthoredExpression(dom, target, f.name) &&
                    working.SetAttributeInPlace(target, f.name, FormatCompactNumber(f.after), nullptr);
            }
            additions += " " + std::string(f.name) + "=\"" + FormatCompactNumber(f.after) + "\"";
            return true;
        };
        if (target < 0) additions += "<" + std::string(kind.tag);
        if (!set(kind.a) || !set(kind.b)) return false;
        if (target < 0) additions += "/>";
    }
    if (!additions.empty()) {
        if (group) {
            if (!working.InsertChildInPlace(list->id, additions, 4u, nullptr)) return false;
        } else if (root) {
            if (root->localName != "ScaleTransform" && root->localName != "SkewTransform" &&
                root->localName != "RotateTransform" && root->localName != "TranslateTransform" &&
                root->localName != "MatrixTransform") return false;
            const auto* current = working.GetElement(root->id);
            const auto& src = working.SourceText();
            const std::string grouped = "<TransformGroup>" +
                src.substr(current->fullSpan.startOffset, current->fullSpan.Length()) +
                additions + "</TransformGroup>";
            const std::vector<aero::XamlTextPatch> patch{{current->fullSpan.startOffset, current->fullSpan.Length(), grouped}};
            const auto updated = aero::XamlDomDocument::ApplyPatches(src, patch);
            if (!aero::XamlDomDocument::Parse(updated, working, nullptr)) return false;
        } else {
            const bool many = additions.find("/><") != std::string::npos;
            if (many) additions = "<TransformGroup>" + additions + "</TransformGroup>";
            if (!xaml_ops::InsertChildAtIndexInPlace(working, elemId, 0u,
                "<" + propName + ">" + additions + "</" + propName + ">", 4u, nullptr)) return false;
        }
    }
    const float pivotX = std::clamp(transform.pivotX, 0.0f, 1.0f);
    const float pivotY = std::clamp(transform.pivotY, 0.0f, 1.0f);
    if (!std::isfinite(pivotX) || !std::isfinite(pivotY)) return false;
    const bool newCenteredTransform = !property && !dom.FindAttribute(elemId, "RenderTransformOrigin") &&
        (differs(changes[0].a) || differs(changes[0].b) ||
         differs(changes[1].a) || differs(changes[1].b) || differs(changes[2].a));
    if (newCenteredTransform || std::fabs(pivotX - prior.pivotX) > 1e-3f ||
        std::fabs(pivotY - prior.pivotY) > 1e-3f) {
        if (HasAuthoredExpression(dom, elemId, "RenderTransformOrigin") ||
            !working.SetAttributeInPlace(elemId, "RenderTransformOrigin",
                FormatCompactNumber(pivotX) + "," + FormatCompactNumber(pivotY), nullptr)) return false;
    }

    return session_.ApplySourcePatchFromDesigner(
        working.SourceText(), "Set Element 2D RenderTransform", std::move(mergeKey));
}

std::optional<std::string> XamlDesignerController::PickElementBrushAtPoint(
    float localX,
    float localY) const {
    std::int32_t hitId = -1;
    if (!HitTestCanvasPoint(localX, localY, hitId, nullptr, true)) {
        if (!HitTestCanvasPoint(localX, localY, hitId, nullptr, false)) {
            return std::nullopt;
        }
    }

    const auto& dom = session_.Dom();
    static constexpr const char* kBrushAttrs[] = {
        "Background", "Fill", "Foreground", "BorderBrush", "Stroke"};

    for (std::int32_t cur = hitId, guard = 0; cur >= 0 && guard < 16; ++guard) {
        const auto* el = dom.GetElement(cur);
        if (!el) break;
        for (const char* attr : kBrushAttrs) {
            if (const auto v = dom.GetAttributeValue(cur, attr); v.has_value() && !TrimSv(*v).empty()) {
                const std::string valStr(TrimSv(*v));
                if (ToLowerCopy(valStr) != "transparent" && valStr != "#00000000") {
                    return valStr;
                }
            }
        }
        cur = el->parentId;
    }
    return std::nullopt;
}

bool XamlDesignerController::ReparentOrReorderElement(
    std::int32_t elemId,
    std::int32_t newParentId,
    int insertIndex,
    float /*canvasW*/,
    float /*canvasH*/,
    std::string* outError) {
    const auto fail = [outError](const char* reason) {
        if (outError) *outError = reason;
        return false;
    };
    if (outError) outError->clear();
    const auto& dom = session_.Dom();
    const auto* el = dom.GetElement(elemId);
    const auto* newParent = dom.GetElement(newParentId);
    const auto* oldParent = el ? dom.GetElement(el->parentId) : nullptr;
    if (!el || !oldParent || !newParent || el == newParent || elemId == isolatedScopeElementId_ ||
        IsNonVisualXamlTag(el->localName)) return fail("Select a visual child and a valid layout container.");
    if (IsNonVisualXamlTag(oldParent->localName)) return fail("Move this property-element value in XAML source.");
    for (const auto* p = newParent; p; p = dom.GetElement(p->parentId)) {
        if (p == el) return fail("An element cannot be moved into its own subtree.");
        if (IsElementLocked(p->id)) return fail("The destination is locked.");
    }
    std::unordered_set<std::int32_t> oldAncestors;
    for (const auto* p = el; p; p = dom.GetElement(p->parentId)) {
        if (IsElementLocked(p->id)) return fail("The selection is locked.");
        if (p != el) oldAncestors.insert(p->id);
    }
    for (const auto& node : dom.Elements()) {
        if (node.fullSpan.startOffset >= el->fullSpan.startOffset &&
            node.fullSpan.endOffset <= el->fullSpan.endOffset && IsElementLocked(node.id)) {
            return fail("The selection contains a locked element.");
        }
    }

    const auto& targetTag = newParent->localName;
    const bool singleContent = IsSingleChildContainerTag(targetTag) || targetTag == "Window" ||
        targetTag == "Page" || targetTag == "UserControl" || targetTag == "ControlTemplate" || targetTag == "DataTemplate";
    if (!singleContent && !IsMultiChildPanelTag(targetTag)) return fail("The destination cannot contain visual children.");
    const bool sameParent = oldParent == newParent;
    const auto preIndex = insertIndex < 0 ? newParent->children.size()
        : std::min(static_cast<std::size_t>(insertIndex), newParent->children.size());
    auto postIndex = preIndex;
    if (sameParent) {
        const auto it = std::find(newParent->children.begin(), newParent->children.end(), elemId);
        if (it == newParent->children.end()) return fail("Cannot resolve the current child position.");
        const auto oldIndex = static_cast<std::size_t>(it - newParent->children.begin());
        if (preIndex > oldIndex) --postIndex;
        if (postIndex == oldIndex) return false; // Unchanged drop slot.
    } else {
        if (xaml_ops::NameScopeOf(dom, oldParent->id) != xaml_ops::NameScopeOf(dom, newParentId)) {
            return fail("Move across XAML name scopes in source to preserve element references.");
        }
        auto oldNamespaces = InheritedXmlNamespaces(dom, oldParent->id);
        auto newNamespaces = InheritedXmlNamespaces(dom, newParentId);
        for (const auto& attr : el->attributes) {
            if (attr.rawName == "xmlns" || attr.prefix == "xmlns") {
                oldNamespaces.erase(attr.rawName);
                newNamespaces.erase(attr.rawName); // Moves with the subtree, so it shadows either parent.
            }
        }
        if (oldNamespaces != newNamespaces) return fail("The destination changes inherited XML namespace declarations.");
        const auto* common = newParent;
        while (common && !oldAncestors.count(common->id)) common = dom.GetElement(common->parentId);
        for (auto* branch : {oldParent, newParent}) {
            for (auto* p = branch; p && p != common; p = dom.GetElement(p->parentId)) {
                if (HasReparentContextBoundary(dom, *p)) {
                    return fail("Moving here could change inherited data, resources, styles, or XML context.");
                }
            }
        }
        if (HasAncestorReference(dom, *el)) {
            return fail("Moving this subtree could change a binding that depends on its parent or siblings.");
        }
        if (singleContent) {
            if (!TrimSv(newParent->innerText).empty() ||
                dom.FindAttribute(newParentId, "Content") || dom.FindAttribute(newParentId, "Child") ||
                HasAuthoredExpression(dom, newParentId, "Content") || HasAuthoredExpression(dom, newParentId, "Child")) {
                return fail("The destination already has content. Move it first.");
            }
            for (auto child : newParent->children) {
                if (const auto* node = dom.GetElement(child); node && !IsNonVisualXamlTag(node->localName)) {
                    return fail("The destination accepts one visual child and already contains one.");
                }
            }
        }
    }

    // Keep the exact subtree bytes: reindentation can change significant
    // whitespace inside a multiline value or under xml:space="preserve".
    const auto span = el->fullSpan;
    std::string snippet = dom.SourceText().substr(span.startOffset, span.Length());
    if (!sameParent) {
        // Margin/alignment apply to all supported parents and move verbatim.
        // Container-specific layout values may be removed only if literal and
        // leaving the container that interprets them, not when they are bindings.
        aero::XamlDomDocument carried;
        if (!aero::XamlDomDocument::Parse(snippet, carried, nullptr)) return fail("Cannot safely parse the moved XAML.");
        const auto id = carried.RootElementId();
        for (const char* key : {"Canvas.Left", "Canvas.Top", "Canvas.Right", "Canvas.Bottom",
                                "Grid.Row", "Grid.Column", "Grid.RowSpan", "Grid.ColumnSpan", "DockPanel.Dock"}) {
            const auto prop = std::string_view(key);
            const auto owner = prop.substr(0u, prop.find('.'));
            const bool leaving = oldParent->localName == owner && targetTag != owner;
            const bool entering = oldParent->localName != owner && targetTag == owner;
            const bool expression = HasAuthoredExpression(carried, id, key);
            const bool attribute = carried.FindAttribute(id, key) != nullptr;
            if ((leaving && expression) || (entering && (expression || attribute))) {
                return fail("The drop would discard or activate an authored container layout property. Edit it in XAML first.");
            }
            if (leaving && attribute && !carried.RemoveAttributeInPlace(id, key)) {
                return fail("Cannot safely convert the moved element's layout.");
            }
        }
        snippet = carried.SourceText();
    }

    const auto insertion = xaml_ops::BuildInsertChildAtIndexPatch(dom, newParentId, preIndex, snippet);
    if (!insertion) return fail("Cannot resolve the destination slot.");
    if (insertion->replaceStart >= span.startOffset && insertion->replaceStart < span.endOffset) {
        return fail("The drop overlaps the moved source.");
    }
    const auto parentOffset = newParent->openTagSpan.startOffset -
        (span.endOffset <= newParent->openTagSpan.startOffset ? span.Length() : 0u);
    const aero::XamlTextPatch removal{span.startOffset, span.Length(), {}};
    auto next = aero::XamlDomDocument::ApplyPatches(dom.SourceText(), {removal, *insertion});
    if (!session_.ApplySourcePatchFromDesigner(next, sameParent ? "Reorder XAML Element" : "Reparent XAML Element")) {
        return fail("Cannot apply the drop to the current XAML document.");
    }
    for (const auto& parent : session_.Dom().Elements()) {
        if (parent.openTagSpan.startOffset == parentOffset && postIndex < parent.children.size()) {
            SelectElement(parent.children[postIndex]);
            break;
        }
    }
    return true;
}

bool XamlDesignerController::RenameElementXName(
    std::int32_t elemId,
    std::string_view newName) {
    const auto& dom = session_.Dom();
    const auto* el = dom.GetElement(elemId);
    if (!el) {
        return false;
    }

    const std::string trimmed(TrimSv(newName));
    const std::string oldName = GetElementNameAttr(dom, elemId);
    if (trimmed == oldName) {
        return false;
    }

    if (trimmed.empty()) {
        aero::XamlDomDocument working = dom;
        bool removed = false;
        if (working.GetAttributeValue(elemId, "x:Name").has_value()) {
            removed = working.RemoveAttributeInPlace(elemId, "x:Name", nullptr) || removed;
        }
        if (working.GetAttributeValue(elemId, "Name").has_value()) {
            removed = working.RemoveAttributeInPlace(elemId, "Name", nullptr) || removed;
        }
        return removed && session_.ApplySourcePatchFromDesigner(working.SourceText(), "Clear Element x:Name");
    }

    // Validate identifier syntax: [A-Za-z_][A-Za-z0-9_]*
    const unsigned char c0 = static_cast<unsigned char>(trimmed.front());
    if (!(std::isalpha(c0) || c0 == '_')) {
        return false;
    }
    for (std::size_t i = 1u; i < trimmed.size(); ++i) {
        const unsigned char ci = static_cast<unsigned char>(trimmed[i]);
        if (!(std::isalnum(ci) || ci == '_')) {
            return false;
        }
    }

    const auto scopeId = xaml_ops::NameScopeOf(dom, elemId);
    std::vector<aero::XamlTextPatch> patches;
    const bool hadPlainNameOnly = !dom.FindAttribute(elemId, "x:Name") && dom.FindAttribute(elemId, "Name");
    const auto rename = dom.BuildSetAttributePatch(elemId, hadPlainNameOnly ? "Name" : "x:Name", trimmed);
    if (!rename) return false;
    patches.push_back(*rename);

    for (const auto& node : dom.Elements()) {
        if (xaml_ops::NameScopeOf(dom, node.id) != scopeId) continue;
        if (node.id != elemId && (dom.GetAttributeValue(node.id, "x:Name") == trimmed ||
                                  dom.GetAttributeValue(node.id, "Name") == trimmed)) {
            return false;
        }
        if (!oldName.empty()) AppendRenameReferences(dom, node, oldName, trimmed, patches);
    }

    // All offsets refer to one immutable document, and undo restores it in one step.
    return session_.ApplySourcePatchFromDesigner(
        aero::XamlDomDocument::ApplyPatches(dom.SourceText(), std::move(patches)), "Rename Element x:Name");
}

} // namespace aero_studio
