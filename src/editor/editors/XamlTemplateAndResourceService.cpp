#include "aero_studio/editors/XamlTemplateAndResourceService.hpp"
#include "aero/compiler/XamlSchemaDef.hpp"
#include "aero_studio/lang/XamlDomEditorOps.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace aero_studio {

namespace {

constexpr float kPi = 3.14159265358979323846f;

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
        if (std::tolower(static_cast<unsigned char>(str[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::string StripPrefixSv(std::string_view raw) {
    raw = TrimSv(raw);
    if (const std::size_t colon = raw.rfind(':'); colon != std::string_view::npos) {
        raw = raw.substr(colon + 1u);
    }
    return std::string(TrimSv(raw));
}

[[nodiscard]] std::string UnwrapTargetType(std::string_view raw) {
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
    std::string s = oss.str();
    if (s.size() >= 3u &&
        static_cast<unsigned char>(s[0]) == 0xEFu &&
        static_cast<unsigned char>(s[1]) == 0xBBu &&
        static_cast<unsigned char>(s[2]) == 0xBFu) {
        s.erase(0u, 3u);
    }
    return s;
}

[[nodiscard]] std::string FormatFloatClean(float v, int decimals = 2) {
    char buf[64]{};
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, static_cast<double>(v));
    std::string s(buf);
    if (s.find('.') != std::string::npos) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    if (s.empty() || s == "-0") return "0";
    return s;
}

[[nodiscard]] std::string IndentSubsequentLines(std::string_view multilineSnippet, std::size_t extraSpaces) {
    std::string out;
    out.reserve(multilineSnippet.size() + 64u);
    const std::string pad(extraSpaces, ' ');
    bool firstLine = true;
    std::size_t pos = 0u;
    while (pos <= multilineSnippet.size()) {
        const std::size_t nl = multilineSnippet.find('\n', pos);
        const std::string_view line = (nl == std::string_view::npos)
            ? multilineSnippet.substr(pos)
            : multilineSnippet.substr(pos, nl - pos);
        if (!firstLine) {
            out.push_back('\n');
            if (!TrimSv(line).empty()) {
                out += pad;
            }
        }
        out.append(line.data(), line.size());
        firstLine = false;
        if (nl == std::string_view::npos) break;
        pos = nl + 1u;
    }
    return out;
}

[[nodiscard]] bool InsertMultilineChildClean(
    aero::XamlDomDocument& dom,
    std::int32_t parentId,
    std::string_view snippet,
    bool atFront,
    std::string* outError) {
    const auto* parent = dom.GetElement(parentId);
    if (!parent) {
        if (outError) *outError = "Invalid parent element ID";
        return false;
    }
    const std::size_t childBaseIndent = parent->leadingLineIndentSpaces + 4u;
    const std::string indented = IndentSubsequentLines(TrimSv(snippet), childBaseIndent);
    if (atFront) {
        return xaml_ops::InsertChildAtIndexInPlace(dom, parentId, 0u, indented, 4u, outError);
    }
    return dom.InsertChildInPlace(parentId, indented, 4u, outError);
}

// Ensures `<Root.Resources>` (or returns root directly if root is `<ResourceDictionary>`) and returns its elementId.
[[nodiscard]] std::int32_t EnsureDocumentResourcesContainer(
    aero::XamlDomDocument& dom,
    std::string* outError) {
    const std::int32_t rootId = dom.RootElementId();
    const auto* rootEl = dom.GetElement(rootId);
    if (!rootEl) {
        if (outError) *outError = "XAML document has no root element";
        return -1;
    }
    const std::string rootLocal = rootEl->localName.empty() ? rootEl->rawName : rootEl->localName;
    if (rootLocal == "ResourceDictionary") {
        return rootId;
    }

    const std::string resPropTag = rootEl->rawName + ".Resources";
    for (std::int32_t childId : rootEl->children) {
        const auto* ch = dom.GetElement(childId);
        if (ch && (ch->rawName == resPropTag || ch->localName == (rootLocal + ".Resources"))) {
            return childId;
        }
    }

    const std::string emptyResBlock = "<" + resPropTag + ">\n</" + resPropTag + ">";
    if (!InsertMultilineChildClean(dom, rootId, emptyResBlock, /*atFront=*/true, outError)) {
        return -1;
    }

    const auto* updatedRoot = dom.GetElement(dom.RootElementId());
    if (!updatedRoot) return -1;
    for (std::int32_t childId : updatedRoot->children) {
        const auto* ch = dom.GetElement(childId);
        if (ch && (ch->rawName == resPropTag || ch->localName == (rootLocal + ".Resources"))) {
            return childId;
        }
    }
    return -1;
}

[[nodiscard]] std::string BuildCommonStatesBlock(
    std::string_view borderTargetName,
    std::string_view hoverColorHex = "#FF2563EB",
    std::string_view pressedColorHex = "#FF1D4ED8") {
    std::string s;
    s += "<VisualStateManager.VisualStateGroups>\n";
    s += "    <VisualStateGroup x:Name=\"CommonStates\">\n";
    s += "        <VisualStateGroup.Transitions>\n";
    s += "            <VisualTransition To=\"Normal\" GeneratedDuration=\"0:0:0.12\"/>\n";
    s += "            <VisualTransition To=\"MouseOver\" GeneratedDuration=\"0:0:0.12\"/>\n";
    s += "            <VisualTransition To=\"Pressed\" GeneratedDuration=\"0:0:0.08\"/>\n";
    s += "            <VisualTransition To=\"Disabled\" GeneratedDuration=\"0:0:0.12\"/>\n";
    s += "        </VisualStateGroup.Transitions>\n";
    s += "        <VisualState x:Name=\"Normal\"/>\n";
    s += "        <VisualState x:Name=\"MouseOver\">\n";
    s += "            <Storyboard>\n";
    if (!borderTargetName.empty()) {
        s += "                <ColorAnimationUsingKeyFrames Storyboard.TargetName=\"" + std::string(borderTargetName) +
             "\" Storyboard.TargetProperty=\"BorderBrush.Color\">\n";
        s += "                    <EasingColorKeyFrame KeyTime=\"0\" Value=\"" + std::string(hoverColorHex) + "\"/>\n";
        s += "                </ColorAnimationUsingKeyFrames>\n";
    } else {
        s += "                <DoubleAnimationUsingKeyFrames Storyboard.TargetProperty=\"Opacity\">\n";
        s += "                    <EasingDoubleKeyFrame KeyTime=\"0\" Value=\"0.95\"/>\n";
        s += "                </DoubleAnimationUsingKeyFrames>\n";
    }
    s += "            </Storyboard>\n";
    s += "        </VisualState>\n";
    s += "        <VisualState x:Name=\"Pressed\">\n";
    s += "            <Storyboard>\n";
    if (!borderTargetName.empty()) {
        s += "                <ColorAnimationUsingKeyFrames Storyboard.TargetName=\"" + std::string(borderTargetName) +
             "\" Storyboard.TargetProperty=\"BorderBrush.Color\">\n";
        s += "                    <EasingColorKeyFrame KeyTime=\"0\" Value=\"" + std::string(pressedColorHex) + "\"/>\n";
        s += "                </ColorAnimationUsingKeyFrames>\n";
    }
    s += "                <DoubleAnimationUsingKeyFrames Storyboard.TargetProperty=\"Opacity\">\n";
    s += "                    <EasingDoubleKeyFrame KeyTime=\"0\" Value=\"0.88\"/>\n";
    s += "                </DoubleAnimationUsingKeyFrames>\n";
    s += "            </Storyboard>\n";
    s += "        </VisualState>\n";
    s += "        <VisualState x:Name=\"Disabled\">\n";
    s += "            <Storyboard>\n";
    s += "                <DoubleAnimationUsingKeyFrames Storyboard.TargetProperty=\"Opacity\">\n";
    s += "                    <EasingDoubleKeyFrame KeyTime=\"0\" Value=\"0.45\"/>\n";
    s += "                </DoubleAnimationUsingKeyFrames>\n";
    s += "            </Storyboard>\n";
    s += "        </VisualState>\n";
    s += "    </VisualStateGroup>\n";
    s += "</VisualStateManager.VisualStateGroups>";
    return s;
}

struct PartRequirement {
    const char* partName;
    const char* expectedType;
};

[[nodiscard]] std::vector<PartRequirement> RequiredPartsForControl(std::string_view controlType) {
    if (controlType == "Button" || controlType == "RepeatButton" || controlType == "ToggleButton") {
        return {{"PART_ContentPresenter", "ContentPresenter"}};
    }
    if (controlType == "CheckBox") {
        return {
            {"PART_CheckBox", "Border"},
            {"PART_CheckMark", "Path"},
            {"PART_ContentPresenter", "ContentPresenter"},
        };
    }
    if (controlType == "RadioButton") {
        return {
            {"PART_RadioRing", "Border"},
            {"PART_ContentPresenter", "ContentPresenter"},
        };
    }
    if (controlType == "Slider" || controlType == "ScrollBar") {
        return {{"PART_Track", "Track"}};
    }
    if (controlType == "ProgressBar") {
        return {
            {"PART_Track", "Border"},
            {"PART_Indicator", "Border"},
        };
    }
    if (controlType == "ScrollViewer") {
        return {
            {"PART_ScrollContentPresenter", "ScrollContentPresenter"},
            {"PART_VerticalScrollBar", "ScrollBar"},
            {"PART_HorizontalScrollBar", "ScrollBar"},
        };
    }
    if (controlType == "ComboBox" || controlType == "ListBox" || controlType == "ListView" || controlType == "ItemsControl") {
        return {{"PART_ItemsPresenter", "ItemsPresenter"}};
    }
    if (controlType == "TextBox" || controlType == "PasswordBox") {
        return {{"PART_ContentHost", "ScrollViewer"}};
    }
    return {};
}

[[nodiscard]] bool PartTypeMatches(std::string_view actualTag, std::string_view expectedType) noexcept {
    if (actualTag == expectedType) return true;
    if (expectedType == "Border" && (actualTag == "Grid" || actualTag == "Rectangle")) return true;
    if (expectedType == "ScrollViewer" && (actualTag == "Border" || actualTag == "ScrollContentPresenter")) return true;
    if (expectedType == "ItemsPresenter" && (actualTag == "StackPanel" || actualTag == "VirtualizingStackPanel")) return true;
    if (expectedType == "ContentPresenter" && actualTag == "TextBlock") return true;
    return false;
}

[[nodiscard]] std::string NormalizePathKey(const std::filesystem::path& p) {
    std::error_code ec;
    const auto canon = std::filesystem::weakly_canonical(p, ec);
    const auto u8 = (ec ? p : canon).generic_u8string();
    std::string s(reinterpret_cast<const char*>(u8.data()), u8.size());
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

[[nodiscard]] std::string ComputeResourcePreview(
    const aero::XamlDomDocument& dom,
    const aero::XamlDomElement& el) {
    const std::string tag = el.localName.empty() ? el.rawName : el.localName;
    if (const auto col = dom.GetAttributeValue(el.id, "Color"); col && !col->empty()) {
        return std::string(*col);
    }
    if (tag == "LinearGradientBrush" || tag == "RadialGradientBrush") {
        std::string firstCol;
        std::string lastCol;
        for (std::int32_t chId : el.children) {
            const auto* ch = dom.GetElement(chId);
            if (!ch) continue;
            if ((ch->localName.empty() ? ch->rawName : ch->localName) == "GradientStop") {
                if (const auto c = dom.GetAttributeValue(chId, "Color")) {
                    if (firstCol.empty()) firstCol.assign(*c);
                    lastCol.assign(*c);
                }
            }
        }
        const std::string prefix = (tag == "RadialGradientBrush") ? "Radial(" : "Linear(";
        if (!firstCol.empty() && !lastCol.empty()) {
            return prefix + firstCol + " -> " + lastCol + ")";
        }
        return tag;
    }
    if (const auto tt = dom.GetAttributeValue(el.id, "TargetType"); tt && !tt->empty()) {
        return UnwrapTargetType(*tt);
    }
    if (const auto dt = dom.GetAttributeValue(el.id, "DataType"); dt && !dt->empty()) {
        return UnwrapTargetType(*dt);
    }
    const std::string_view inner = TrimSv(el.innerText);
    if (!inner.empty() && inner.size() <= 48u) {
        return std::string(inner);
    }
    return tag;
}

} // namespace

// ============================================================================
// XamlResourceGraphIndex
// ============================================================================

void XamlResourceGraphIndex::Clear() noexcept {
    entries_.clear();
}

std::vector<std::string> XamlResourceGraphIndex::AllKeys() const {
    std::vector<std::string> keys;
    keys.reserve(entries_.size());
    std::unordered_set<std::string_view> seen;
    seen.reserve(entries_.size());
    for (const auto& e : entries_) {
        if (seen.insert(e.key).second) {
            keys.push_back(e.key);
        }
    }
    return keys;
}

const XamlResourceEntry* XamlResourceGraphIndex::FindByKey(std::string_view key) const noexcept {
    // Prefer Local over Merged over App (entries are indexed Local first or searched in priority order)
    const XamlResourceEntry* fallback = nullptr;
    for (const auto& e : entries_) {
        if (e.key == key) {
            if (e.scopeLabel == "Local") return &e;
            if (!fallback) fallback = &e;
        }
    }
    return fallback;
}

void XamlResourceGraphIndex::IndexSingleDocument(
    std::string_view xamlText,
    std::string_view scopeLabel,
    const std::filesystem::path& absPath,
    const std::filesystem::path& projectRoot) {
    aero::XamlDomDocument dom;
    if (!aero::XamlDomDocument::Parse(xamlText, dom, nullptr)) {
        return;
    }
    IndexParsedDocument(dom, scopeLabel, absPath, projectRoot);
}

void XamlResourceGraphIndex::IndexParsedDocument(
    const aero::XamlDomDocument& dom,
    std::string_view scopeLabel,
    const std::filesystem::path& absPath,
    const std::filesystem::path& projectRoot) {
    auto toU8 = [](const std::filesystem::path& p) {
        const auto u8 = p.generic_u8string();
        return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
    };
    std::string absStr = absPath.empty() ? std::string{} : toU8(absPath);
    std::string relStr = absStr;
    if (!absPath.empty() && !projectRoot.empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(absPath, projectRoot, ec);
        if (!ec && !rel.empty()) {
            relStr = toU8(rel);
        }
    }

    for (const auto& el : dom.Elements()) {
        const auto xKey = dom.GetAttributeValue(el.id, "x:Key");
        if (!xKey || xKey->empty()) continue;

        XamlResourceEntry entry;
        entry.key = std::string(*xKey);
        entry.kind = el.localName.empty() ? el.rawName : el.localName;
        entry.previewValue = ComputeResourcePreview(dom, el);
        entry.scopeLabel = std::string(scopeLabel);
        entry.absPath = absStr;
        entry.relPath = relStr;
        entry.line1Based = el.openTagSpan.startLine;
        entry.elementId = el.id;
        entries_.push_back(std::move(entry));
    }
}

void XamlResourceGraphIndex::ScanDocumentAndMergedDictionaries(
    const std::filesystem::path& filePath,
    std::string_view overrideText,
    std::string_view scopeLabel,
    const std::filesystem::path& projectRoot,
    const std::unordered_map<std::string, std::string>& unsavedBuffers,
    std::unordered_set<std::string>& visitedNormPaths,
    const aero::XamlDomDocument* overrideDom) {
    if (!filePath.empty()) {
        if (!visitedNormPaths.insert(NormalizePathKey(filePath)).second) return;
    }

    aero::XamlDomDocument parsed;
    if (!overrideDom || overrideText.empty() || overrideDom->SourceText() != overrideText) {
        std::string diskText;
        std::string_view content = overrideText;
        if (content.empty() && !filePath.empty()) {
            const auto genU8 = filePath.generic_u8string();
            const std::string genericKey(reinterpret_cast<const char*>(genU8.data()), genU8.size());
            if (const auto it = unsavedBuffers.find(genericKey); it != unsavedBuffers.end()) {
                content = it->second;
            } else {
                diskText = ReadUtf8File(filePath);
                content = diskText;
            }
        }
        if (content.empty() || !aero::XamlDomDocument::Parse(content, parsed, nullptr)) return;
        overrideDom = &parsed;
    }
    const auto& dom = *overrideDom;

    // Follow `<ResourceDictionary Source="..."/>` inside `MergedDictionaries` first so overrides win naturally
    for (const auto& el : dom.Elements()) {
        const std::string tag = el.localName.empty() ? el.rawName : el.localName;
        if (tag != "ResourceDictionary") continue;
        const auto srcAttr = dom.GetAttributeValue(el.id, "Source");
        if (!srcAttr || srcAttr->empty()) continue;

        std::string srcRel(*srcAttr);
        // Strip pack://application:,,,/ prefix if present
        if (const std::size_t comp = srcRel.find(";component/"); comp != std::string::npos) {
            srcRel = srcRel.substr(comp + 11u);
        } else if (StartsWithIgnoreCase(srcRel, "pack://application:,,,/")) {
            srcRel = srcRel.substr(23u);
        }
        while (!srcRel.empty() && (srcRel.front() == '/' || srcRel.front() == '\\')) {
            srcRel.erase(srcRel.begin());
        }

        std::filesystem::path resolved;
        std::error_code ec;
        if (!filePath.empty()) {
            const auto sibling = filePath.parent_path() / srcRel;
            if (std::filesystem::exists(sibling, ec)) {
                resolved = sibling;
            }
        }
        if (resolved.empty() && !projectRoot.empty()) {
            const auto fromRoot = projectRoot / srcRel;
            if (std::filesystem::exists(fromRoot, ec)) {
                resolved = fromRoot;
            } else if (std::filesystem::exists(projectRoot / "ui" / srcRel, ec)) {
                resolved = projectRoot / "ui" / srcRel;
            }
        }
        if (!resolved.empty()) {
            ScanDocumentAndMergedDictionaries(resolved, {}, "Merged", projectRoot, unsavedBuffers, visitedNormPaths);
        }
    }

    IndexParsedDocument(dom, scopeLabel, filePath, projectRoot);
}

void XamlResourceGraphIndex::RebuildFromProject(
    const std::filesystem::path& projectRoot,
    const std::filesystem::path& activeXamlPath,
    std::string_view activeXamlOverrideText,
    const std::unordered_map<std::string, std::string>& unsavedBuffers,
    const aero::XamlDomDocument* activeDom) {
    entries_.clear();
    std::unordered_set<std::string> visited;

    // 1. Active XAML document ("Local") + its MergedDictionaries
    if (!activeXamlPath.empty() || !activeXamlOverrideText.empty()) {
        ScanDocumentAndMergedDictionaries(
            activeXamlPath, activeXamlOverrideText, "Local", projectRoot, unsavedBuffers, visited, activeDom);
    }

    if (projectRoot.empty()) return;

    // 2. App.xaml ("App") + its MergedDictionaries
    std::error_code ec;
    const std::filesystem::path appCandidates[] = {
        projectRoot / "App.xaml",
        projectRoot / "ui" / "App.xaml",
    };
    for (const auto& appPath : appCandidates) {
        if (std::filesystem::exists(appPath, ec)) {
            ScanDocumentAndMergedDictionaries(appPath, {}, "App", projectRoot, unsavedBuffers, visited);
        }
    }

    // 3. Any other ResourceDictionary `.xaml` files across the project ("Merged")
    if (std::filesystem::exists(projectRoot, ec)) {
        for (auto it = std::filesystem::recursive_directory_iterator(
                 projectRoot, std::filesystem::directory_options::skip_permission_denied, ec);
             !ec && it != std::filesystem::recursive_directory_iterator();
             it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const auto extU8 = it->path().extension().generic_u8string();
            std::string ext(reinterpret_cast<const char*>(extU8.data()), extU8.size());
            for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (ext != ".xaml") continue;

            const auto fnameU8 = it->path().filename().generic_u8string();
            const std::string fname(reinterpret_cast<const char*>(fnameU8.data()), fnameU8.size());
            const std::string scope = (fname == "App.xaml") ? "App" : "Merged";
            ScanDocumentAndMergedDictionaries(it->path(), {}, scope, projectRoot, unsavedBuffers, visited);
        }
    }
}

// ============================================================================
// XamlTemplateAndResourceService — ControlTemplate Synthesis & PART_* Contract
// ============================================================================

std::string XamlTemplateAndResourceService::SynthesizeDefaultControlTemplate(
    std::string_view controlTag,
    std::string_view styleKey) {
    const std::string tag = StripPrefixSv(controlTag).empty() ? "Button" : StripPrefixSv(controlTag);
    const std::string key = TrimSv(styleKey).empty() ? (tag + "TemplateStyle") : std::string(TrimSv(styleKey));

    std::string body;
    if (tag == "CheckBox") {
        body += "<Border x:Name=\"RootBorder\" Background=\"Transparent\" Padding=\"{TemplateBinding Padding}\">\n";
        body += IndentSubsequentLines(BuildCommonStatesBlock("PART_CheckBox"), 4u) + "\n";
        body += "    <StackPanel Orientation=\"Horizontal\" Spacing=\"8\" VerticalAlignment=\"Center\">\n";
        body += "        <Grid Width=\"18\" Height=\"18\" VerticalAlignment=\"Center\">\n";
        body += "            <Border x:Name=\"PART_CheckBox\" Width=\"18\" Height=\"18\" Background=\"#FF1E293B\" BorderBrush=\"#FF475569\" BorderThickness=\"1\" CornerRadius=\"3\"/>\n";
        body += "            <Path x:Name=\"PART_CheckMark\" Data=\"M 3.5,9.2 L 7.2,13.0 L 14.5,5.0\" Stroke=\"#FF38BDF8\" StrokeThickness=\"2\" Stretch=\"None\"/>\n";
        body += "        </Grid>\n";
        body += "        <ContentPresenter x:Name=\"PART_ContentPresenter\" VerticalAlignment=\"Center\"/>\n";
        body += "    </StackPanel>\n";
        body += "</Border>";
    } else if (tag == "RadioButton") {
        body += "<Border x:Name=\"RootBorder\" Background=\"Transparent\" Padding=\"{TemplateBinding Padding}\">\n";
        body += IndentSubsequentLines(BuildCommonStatesBlock("PART_RadioRing"), 4u) + "\n";
        body += "    <StackPanel Orientation=\"Horizontal\" Spacing=\"8\" VerticalAlignment=\"Center\">\n";
        body += "        <Grid Width=\"18\" Height=\"18\" VerticalAlignment=\"Center\">\n";
        body += "            <Border x:Name=\"PART_RadioRing\" Width=\"18\" Height=\"18\" Background=\"#FF1E293B\" BorderBrush=\"#FF475569\" BorderThickness=\"1\" CornerRadius=\"9\"/>\n";
        body += "            <Ellipse x:Name=\"RadioDot\" Width=\"8\" Height=\"8\" Fill=\"#FF38BDF8\" HorizontalAlignment=\"Center\" VerticalAlignment=\"Center\"/>\n";
        body += "        </Grid>\n";
        body += "        <ContentPresenter x:Name=\"PART_ContentPresenter\" VerticalAlignment=\"Center\"/>\n";
        body += "    </StackPanel>\n";
        body += "</Border>";
    } else if (tag == "Slider") {
        body += "<Grid x:Name=\"RootGrid\" MinHeight=\"20\">\n";
        body += IndentSubsequentLines(BuildCommonStatesBlock("TrackRail"), 4u) + "\n";
        body += "    <Border x:Name=\"TrackRail\" Height=\"4\" Background=\"#FF334155\" BorderBrush=\"#FF475569\" BorderThickness=\"1\" CornerRadius=\"2\" VerticalAlignment=\"Center\"/>\n";
        body += "    <Track x:Name=\"PART_Track\">\n";
        body += "        <Track.Thumb>\n";
        body += "            <Thumb Width=\"14\" Height=\"14\" Background=\"#FF38BDF8\"/>\n";
        body += "        </Track.Thumb>\n";
        body += "    </Track>\n";
        body += "</Grid>";
    } else if (tag == "ProgressBar") {
        body += "<Border x:Name=\"PART_Track\" Background=\"{TemplateBinding Background}\" BorderBrush=\"{TemplateBinding BorderBrush}\" BorderThickness=\"{TemplateBinding BorderThickness}\" CornerRadius=\"5\" ClipToBounds=\"True\" MinHeight=\"10\">\n";
        body += IndentSubsequentLines(BuildCommonStatesBlock("PART_Track"), 4u) + "\n";
        body += "    <Border x:Name=\"PART_Indicator\" Background=\"{TemplateBinding Foreground}\" CornerRadius=\"5\" HorizontalAlignment=\"Left\"/>\n";
        body += "</Border>";
    } else if (tag == "ScrollViewer") {
        body += "<Grid x:Name=\"RootGrid\">\n";
        body += IndentSubsequentLines(BuildCommonStatesBlock(""), 4u) + "\n";
        body += "    <Grid.ColumnDefinitions>\n";
        body += "        <ColumnDefinition Width=\"*\"/>\n";
        body += "        <ColumnDefinition Width=\"Auto\"/>\n";
        body += "    </Grid.ColumnDefinitions>\n";
        body += "    <Grid.RowDefinitions>\n";
        body += "        <RowDefinition Height=\"*\"/>\n";
        body += "        <RowDefinition Height=\"Auto\"/>\n";
        body += "    </Grid.RowDefinitions>\n";
        body += "    <ScrollContentPresenter x:Name=\"PART_ScrollContentPresenter\" Grid.Row=\"0\" Grid.Column=\"0\"/>\n";
        body += "    <ScrollBar x:Name=\"PART_VerticalScrollBar\" Grid.Row=\"0\" Grid.Column=\"1\" Orientation=\"Vertical\" Width=\"12\"/>\n";
        body += "    <ScrollBar x:Name=\"PART_HorizontalScrollBar\" Grid.Row=\"1\" Grid.Column=\"0\" Orientation=\"Horizontal\" Height=\"12\"/>\n";
        body += "</Grid>";
    } else if (tag == "ComboBox" || tag == "ListBox" || tag == "ListView" || tag == "ItemsControl") {
        body += "<Border x:Name=\"RootBorder\" Background=\"{TemplateBinding Background}\" BorderBrush=\"{TemplateBinding BorderBrush}\" BorderThickness=\"{TemplateBinding BorderThickness}\" CornerRadius=\"6\" Padding=\"4\">\n";
        body += IndentSubsequentLines(BuildCommonStatesBlock("RootBorder"), 4u) + "\n";
        body += "    <ScrollViewer>\n";
        body += "        <ItemsPresenter x:Name=\"PART_ItemsPresenter\"/>\n";
        body += "    </ScrollViewer>\n";
        body += "</Border>";
    } else if (tag == "TextBox" || tag == "PasswordBox") {
        body += "<Border x:Name=\"RootBorder\" Background=\"{TemplateBinding Background}\" BorderBrush=\"{TemplateBinding BorderBrush}\" BorderThickness=\"{TemplateBinding BorderThickness}\" CornerRadius=\"4\" Padding=\"{TemplateBinding Padding}\">\n";
        body += IndentSubsequentLines(BuildCommonStatesBlock("RootBorder"), 4u) + "\n";
        body += "    <ScrollViewer x:Name=\"PART_ContentHost\"/>\n";
        body += "</Border>";
    } else {
        // Button / RepeatButton / ToggleButton / ContentControl default
        body += "<Border x:Name=\"RootBorder\" Background=\"{TemplateBinding Background}\" BorderBrush=\"{TemplateBinding BorderBrush}\" BorderThickness=\"{TemplateBinding BorderThickness}\" CornerRadius=\"6\" Padding=\"{TemplateBinding Padding}\">\n";
        body += IndentSubsequentLines(BuildCommonStatesBlock("RootBorder"), 4u) + "\n";
        body += "    <ContentPresenter x:Name=\"PART_ContentPresenter\" HorizontalAlignment=\"{TemplateBinding HorizontalContentAlignment}\" VerticalAlignment=\"{TemplateBinding VerticalContentAlignment}\"/>\n";
        body += "</Border>";
    }

    std::string out;
    out += "<Style x:Key=\"" + key + "\" TargetType=\"" + tag + "\">\n";
    out += "    <Setter Property=\"Template\">\n";
    out += "        <Setter.Value>\n";
    out += "            <ControlTemplate TargetType=\"" + tag + "\">\n";
    out += "                " + IndentSubsequentLines(body, 16u) + "\n";
    out += "            </ControlTemplate>\n";
    out += "        </Setter.Value>\n";
    out += "    </Setter>\n";
    out += "</Style>";
    return out;
}

bool XamlTemplateAndResourceService::InjectControlTemplateCopy(
    aero::XamlDomDocument& dom,
    std::int32_t targetControlElemId,
    std::string_view styleKey,
    std::int32_t* outTemplateElemId,
    std::string* outError) {
    const auto* ctrlEl = dom.GetElement(targetControlElemId);
    if (!ctrlEl) {
        if (outError) *outError = "Selected control element does not exist";
        return false;
    }
    const std::string ctrlTag = ctrlEl->localName.empty() ? ctrlEl->rawName : ctrlEl->localName;
    std::string key = std::string(TrimSv(styleKey));
    if (key.empty()) {
        if (const auto nm = dom.GetAttributeValue(targetControlElemId, "x:Name"); nm && !nm->empty()) {
            key = std::string(*nm) + "TemplateStyle";
        } else {
            key = ctrlTag + "TemplateStyle";
        }
    }

    // Bind Style="{StaticResource <key>}" on the control first (before inserting before it shifts element IDs)
    if (!dom.SetAttributeInPlace(targetControlElemId, "Style", "{StaticResource " + key + "}", outError)) {
        return false;
    }

    const std::int32_t resContainerId = EnsureDocumentResourcesContainer(dom, outError);
    if (resContainerId < 0) {
        return false;
    }

    const std::string styleXml = SynthesizeDefaultControlTemplate(ctrlTag, key);
    if (!InsertMultilineChildClean(dom, resContainerId, styleXml, /*atFront=*/false, outError)) {
        return false;
    }

    if (outTemplateElemId != nullptr) {
        *outTemplateElemId = -1;
        for (const auto& el : dom.Elements()) {
            if ((el.localName.empty() ? el.rawName : el.localName) == "Style") {
                if (const auto k = dom.GetAttributeValue(el.id, "x:Key"); k && *k == key) {
                    // Find descendant <ControlTemplate>
                    std::vector<std::int32_t> q = el.children;
                    while (!q.empty()) {
                        const std::int32_t cid = q.back();
                        q.pop_back();
                        const auto* ce = dom.GetElement(cid);
                        if (!ce) continue;
                        if ((ce->localName.empty() ? ce->rawName : ce->localName) == "ControlTemplate") {
                            *outTemplateElemId = cid;
                            break;
                        }
                        q.insert(q.end(), ce->children.begin(), ce->children.end());
                    }
                    break;
                }
            }
        }
    }
    return true;
}

bool XamlTemplateAndResourceService::InjectDataTemplateCopy(
    aero::XamlDomDocument& dom,
    std::int32_t targetItemsControlId,
    std::string_view templateKey,
    std::int32_t* outTemplateElemId,
    std::string* outError) {
    const auto* ctrlEl = dom.GetElement(targetItemsControlId);
    if (!ctrlEl) {
        if (outError) *outError = "Selected collection control does not exist";
        return false;
    }
    const std::string ctrlTag = ctrlEl->localName.empty() ? ctrlEl->rawName : ctrlEl->localName;
    std::string key = std::string(TrimSv(templateKey));
    if (key.empty()) {
        if (const auto nm = dom.GetAttributeValue(targetItemsControlId, "x:Name"); nm && !nm->empty()) {
            key = std::string(*nm) + "ItemTemplate";
        } else {
            key = ctrlTag + "ItemTemplate";
        }
    }

    if (!dom.SetAttributeInPlace(targetItemsControlId, "ItemTemplate", "{StaticResource " + key + "}", outError)) {
        return false;
    }

    const std::int32_t resContainerId = EnsureDocumentResourcesContainer(dom, outError);
    if (resContainerId < 0) return false;

    const std::string dtXml =
        "<DataTemplate x:Key=\"" + aero::EncodeXmlAttributeValue(key, '"') + "\">\n"
        "    <Border Background=\"#FF1E293B\" BorderBrush=\"#FF334155\" BorderThickness=\"1\" CornerRadius=\"6\" Padding=\"10,6\" Margin=\"0,0,0,4\">\n"
        "        <Grid>\n"
        "            <Grid.ColumnDefinitions>\n"
        "                <ColumnDefinition Width=\"*\"/>\n"
        "                <ColumnDefinition Width=\"Auto\"/>\n"
        "            </Grid.ColumnDefinitions>\n"
        "            <TextBlock Text=\"{Binding Title, FallbackValue='Item Entry'}\" Foreground=\"#FFF8FAFC\" FontSize=\"12\" FontWeight=\"SemiBold\" VerticalAlignment=\"Center\"/>\n"
        "            <TextBlock Grid.Column=\"1\" Text=\"{Binding Value, FallbackValue='x1'}\" Foreground=\"#FF38BDF8\" FontSize=\"11.5\" VerticalAlignment=\"Center\"/>\n"
        "        </Grid>\n"
        "    </Border>\n"
        "</DataTemplate>";

    if (!InsertMultilineChildClean(dom, resContainerId, dtXml, /*atFront=*/false, outError)) {
        return false;
    }

    if (outTemplateElemId != nullptr) {
        *outTemplateElemId = -1;
        for (const auto& el : dom.Elements()) {
            if ((el.localName.empty() ? el.rawName : el.localName) == "DataTemplate") {
                if (const auto k = dom.GetAttributeValue(el.id, "x:Key"); k && *k == key) {
                    *outTemplateElemId = el.id;
                    break;
                }
            }
        }
    }
    return true;
}

bool XamlTemplateAndResourceService::SetItemsPanelKind(
    aero::XamlDomDocument& dom,
    std::int32_t targetItemsControlId,
    std::string_view panelKind,
    std::string* outError) {
    const auto* el = dom.GetElement(targetItemsControlId);
    if (!el) {
        if (outError) *outError = "Invalid collection element";
        return false;
    }
    const std::string rawOwner = el->rawName;
    const std::string localOwner = el->localName.empty() ? el->rawName : el->localName;
    const std::string propTag = rawOwner + ".ItemsPanel";
    const std::string localPropTag = localOwner + ".ItemsPanel";

    for (std::int32_t chId : el->children) {
        const auto* ch = dom.GetElement(chId);
        if (ch && (ch->rawName == propTag || ch->localName == localPropTag)) {
            (void)dom.RemoveElementInPlace(chId, nullptr);
            break;
        }
    }

    const std::string cleanPanel(TrimSv(panelKind));
    std::string panelInner = "<StackPanel Orientation=\"Vertical\" Spacing=\"4\"/>";
    if (cleanPanel == "WrapPanel") {
        panelInner = "<WrapPanel Orientation=\"Horizontal\"/>";
    } else if (cleanPanel == "StackHorizontal") {
        panelInner = "<StackPanel Orientation=\"Horizontal\" Spacing=\"6\"/>";
    } else if (cleanPanel == "UniformGrid") {
        panelInner = "<UniformGrid Columns=\"4\"/>";
    }

    const std::string block =
        "<" + propTag + ">\n"
        "    <ItemsPanelTemplate>\n"
        "        " + panelInner + "\n"
        "    </ItemsPanelTemplate>\n"
        "</" + propTag + ">";
    return InsertMultilineChildClean(dom, targetItemsControlId, block, /*atFront=*/true, outError);
}

bool XamlTemplateAndResourceService::ExtractElementToUserControl(
    aero::XamlDomDocument& dom,
    std::int32_t elemId,
    std::string_view componentName,
    std::string& outUserControlXaml,
    std::string* outError) {
    outUserControlXaml.clear();
    const auto* el = dom.GetElement(elemId);
    if (!el || elemId == dom.RootElementId() || el->parentId < 0) {
        if (outError) *outError = "Select a non-root child element to extract into a UserControl";
        return false;
    }

    std::string cleanComp(TrimSv(componentName));
    cleanComp.erase(std::remove_if(cleanComp.begin(), cleanComp.end(), [](char c) {
        return !(std::isalnum(static_cast<unsigned char>(c)) || c == '_');
    }), cleanComp.end());
    if (cleanComp.empty()) cleanComp = "ReusableCard";
    if (std::isdigit(static_cast<unsigned char>(cleanComp.front()))) {
        cleanComp.insert(0u, "Uc");
    }

    std::vector<std::pair<std::string, std::string>> hostPlacementAttrs;
    std::vector<std::string> stripFromInnerRoot;
    for (const auto& a : el->attributes) {
        if (a.localName == "Margin" || a.localName == "HorizontalAlignment" || a.localName == "VerticalAlignment" ||
            a.localName.find('.') != std::string::npos || a.rawName == "x:Name" || a.localName == "Name") {
            hostPlacementAttrs.emplace_back(a.rawName, a.value);
            if (a.localName.find('.') != std::string::npos || a.localName == "Margin" ||
                a.rawName == "x:Name" || a.localName == "Name") {
                stripFromInnerRoot.push_back(a.rawName);
            }
        }
    }

    aero::XamlDomDocument subDoc = dom;
    for (const auto& rmAttr : stripFromInnerRoot) {
        (void)subDoc.RemoveAttributeInPlace(elemId, rmAttr, nullptr);
    }
    const std::string bodySnippet = xaml_ops::ExtractElementNormalizedSnippet(subDoc, elemId);
    if (bodySnippet.empty()) {
        if (outError) *outError = "Failed to extract element XAML subtree";
        return false;
    }

    outUserControlXaml =
        "<UserControl xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "             xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "             xmlns:d=\"http://schemas.microsoft.com/expression/blend/2008\"\n"
        "             xmlns:mc=\"http://schemas.openxmlformats.org/markup-compatibility/2006\"\n"
        "             mc:Ignorable=\"d\"\n"
        "             x:Class=\"Project.UI." + cleanComp + "\">\n"
        "    " + IndentSubsequentLines(bodySnippet, 4u) + "\n"
        "</UserControl>\n";

    const std::int32_t rootId = dom.RootElementId();
    if (const auto* rootEl = dom.GetElement(rootId)) {
        bool hasLocalNs = false;
        for (const auto& a : rootEl->attributes) {
            if (a.rawName == "xmlns:local") {
                hasLocalNs = true;
                break;
            }
        }
        if (!hasLocalNs) {
            (void)dom.SetAttributeInPlace(rootId, "xmlns:local", "clr-namespace:Project.UI", nullptr);
        }
    }

    const auto* refreshedEl = dom.GetElement(elemId);
    if (!refreshedEl || refreshedEl->parentId < 0) return false;
    const std::int32_t parentId = refreshedEl->parentId;
    const auto* pEl = dom.GetElement(parentId);
    if (!pEl) return false;

    std::size_t childIdx = 0u;
    for (std::size_t i = 0u; i < pEl->children.size(); ++i) {
        if (pEl->children[i] == elemId) {
            childIdx = i;
            break;
        }
    }

    std::string instanceTag = "<local:" + cleanComp;
    for (const auto& [k, v] : hostPlacementAttrs) {
        instanceTag += " " + k + "=\"" + aero::EncodeXmlAttributeValue(v, '"') + "\"";
    }
    instanceTag += "/>";

    if (!dom.RemoveElementInPlace(elemId, outError)) {
        return false;
    }
    const std::string reindented = xaml_ops::ReindentSnippetForParentInsertion(
        dom, parentId, childIdx, instanceTag, 4u);
    return xaml_ops::InsertChildAtIndexInPlace(dom, parentId, childIdx, reindented, 4u, outError);
}

std::string XamlTemplateAndResourceService::ResolveTemplateTargetType(
    const aero::XamlDomDocument& dom,
    std::int32_t templateElemId) {
    std::int32_t cur = templateElemId;
    for (int depth = 0; depth < 6 && cur >= 0; ++depth) {
        const auto* el = dom.GetElement(cur);
        if (!el) break;
        if (const auto tt = dom.GetAttributeValue(cur, "TargetType"); tt && !tt->empty()) {
            return UnwrapTargetType(*tt);
        }
        cur = el->parentId;
    }
    return {};
}

std::vector<XamlTemplatePartStatus> XamlTemplateAndResourceService::ValidateTemplateParts(
    const aero::XamlDomDocument& dom,
    std::int32_t templateElemId) {
    std::vector<XamlTemplatePartStatus> results;
    const auto* tplEl = dom.GetElement(templateElemId);
    if (!tplEl) return results;

    const std::string targetType = ResolveTemplateTargetType(dom, templateElemId);
    const auto reqs = RequiredPartsForControl(targetType);
    if (reqs.empty()) return results;

    // Collect all descendants of `templateElemId`
    std::vector<const aero::XamlDomElement*> descendants;
    std::vector<std::int32_t> stack = tplEl->children;
    while (!stack.empty()) {
        const std::int32_t cid = stack.back();
        stack.pop_back();
        const auto* ce = dom.GetElement(cid);
        if (!ce) continue;
        descendants.push_back(ce);
        stack.insert(stack.end(), ce->children.begin(), ce->children.end());
    }

    results.reserve(reqs.size());
    for (const auto& req : reqs) {
        XamlTemplatePartStatus status;
        status.partName = req.partName;
        status.expectedType = req.expectedType;
        for (const auto* desc : descendants) {
            const auto xName = dom.GetAttributeValue(desc->id, "x:Name");
            const auto plainName = dom.GetAttributeValue(desc->id, "Name");
            const std::string_view foundName = xName ? *xName : (plainName ? *plainName : std::string_view{});
            if (foundName == req.partName) {
                status.present = true;
                status.elementId = desc->id;
                status.actualType = desc->localName.empty() ? desc->rawName : desc->localName;
                status.typeMatches = PartTypeMatches(status.actualType, req.expectedType);
                break;
            }
        }
        results.push_back(std::move(status));
    }
    return results;
}

std::string XamlTemplateAndResourceService::BuildMissingPartSnippet(
    std::string_view partName,
    std::string_view expectedType) {
    const std::string pName(TrimSv(partName));
    const std::string eType = TrimSv(expectedType).empty() ? "Border" : std::string(TrimSv(expectedType));

    if (pName == "PART_ContentPresenter" || eType == "ContentPresenter") {
        return "<ContentPresenter x:Name=\"" + pName +
               "\" HorizontalAlignment=\"{TemplateBinding HorizontalContentAlignment}\""
               " VerticalAlignment=\"{TemplateBinding VerticalContentAlignment}\"/>";
    }
    if (pName == "PART_CheckMark" || eType == "Path") {
        return "<Path x:Name=\"" + pName +
               "\" Data=\"M 3.5,9.2 L 7.2,13.0 L 14.5,5.0\" Stroke=\"#FF38BDF8\" StrokeThickness=\"2\" Stretch=\"None\"/>";
    }
    if (pName == "PART_CheckBox") {
        return "<Border x:Name=\"PART_CheckBox\" Width=\"18\" Height=\"18\" Background=\"#FF1E293B\" BorderBrush=\"#FF475569\" BorderThickness=\"1\" CornerRadius=\"3\"/>";
    }
    if (pName == "PART_RadioRing") {
        return "<Border x:Name=\"PART_RadioRing\" Width=\"18\" Height=\"18\" Background=\"#FF1E293B\" BorderBrush=\"#FF475569\" BorderThickness=\"1\" CornerRadius=\"9\"/>";
    }
    if (pName == "PART_Track" && eType == "Track") {
        return "<Track x:Name=\"PART_Track\"><Track.Thumb><Thumb Width=\"14\" Height=\"14\" Background=\"#FF38BDF8\"/></Track.Thumb></Track>";
    }
    if (pName == "PART_Indicator") {
        return "<Border x:Name=\"PART_Indicator\" Background=\"{TemplateBinding Foreground}\" CornerRadius=\"4\" HorizontalAlignment=\"Left\"/>";
    }
    if (pName == "PART_VerticalScrollBar") {
        return "<ScrollBar x:Name=\"PART_VerticalScrollBar\" Orientation=\"Vertical\" Width=\"12\" HorizontalAlignment=\"Right\"/>";
    }
    if (pName == "PART_HorizontalScrollBar") {
        return "<ScrollBar x:Name=\"PART_HorizontalScrollBar\" Orientation=\"Horizontal\" Height=\"12\" VerticalAlignment=\"Bottom\"/>";
    }
    if (pName == "PART_ScrollContentPresenter") {
        return "<ScrollContentPresenter x:Name=\"PART_ScrollContentPresenter\"/>";
    }
    if (pName == "PART_ItemsPresenter" || eType == "ItemsPresenter") {
        return "<ItemsPresenter x:Name=\"" + pName + "\"/>";
    }
    return "<" + eType + " x:Name=\"" + pName + "\"/>";
}

bool XamlTemplateAndResourceService::FixMissingTemplatePart(
    aero::XamlDomDocument& dom,
    std::int32_t templateElemId,
    std::string_view partName,
    std::string* outError) {
    const auto parts = ValidateTemplateParts(dom, templateElemId);
    std::string expectedType = "Border";
    for (const auto& p : parts) {
        if (p.partName == partName) {
            if (p.present) return true;
            expectedType = p.expectedType;
            break;
        }
    }
    const auto* tplEl = dom.GetElement(templateElemId);
    if (!tplEl) {
        if (outError) *outError = "ControlTemplate element not found";
        return false;
    }
    // Insert inside the visual root of the ControlTemplate if one exists
    std::int32_t hostId = templateElemId;
    for (std::int32_t chId : tplEl->children) {
        const auto* ch = dom.GetElement(chId);
        if (!ch) continue;
        const std::string t = ch->localName.empty() ? ch->rawName : ch->localName;
        if (t.find('.') == std::string::npos) {
            hostId = chId;
            break;
        }
    }
    const std::string snippet = BuildMissingPartSnippet(partName, expectedType);
    return InsertMultilineChildClean(dom, hostId, snippet, /*atFront=*/false, outError);
}

// ============================================================================
// Lossless DOM Refactorings: Extract Resource, Extract Style & Gradient Brush
// ============================================================================

bool XamlTemplateAndResourceService::ExtractAttributeToResource(
    aero::XamlDomDocument& dom,
    std::int32_t elemId,
    std::string_view attrName,
    std::string_view resourceKey,
    bool useDynamicResource,
    std::string* outError) {
    const auto* el = dom.GetElement(elemId);
    const std::string_view cleanKey = TrimSv(resourceKey);
    if (!el || attrName.empty() || cleanKey.empty()) {
        if (outError) *outError = "Invalid element, attribute, or resource key";
        return false;
    }

    const std::string tag = el->localName.empty() ? el->rawName : el->localName;
    const auto curValOpt = dom.GetAttributeValue(elemId, attrName);
    if (!curValOpt || curValOpt->empty()) {
        if (outError) *outError = "Attribute '" + std::string(attrName) + "' has no local value to extract";
        return false;
    }
    const std::string valStr(*curValOpt);

    std::string resourceSnippet;
    const std::string escapedKey = aero::EncodeXmlAttributeValue(cleanKey, '"');
    const std::string escapedVal = aero::EncodeXmlAttributeValue(valStr, '"');

    if (aero::IsXamlBrushPropertyFor(tag, attrName) || (!valStr.empty() && valStr.front() == '#')) {
        resourceSnippet = "<SolidColorBrush x:Key=\"" + escapedKey + "\" Color=\"" + escapedVal + "\"/>";
    } else if (aero::IsXamlThicknessPropertyFor(tag, attrName)) {
        resourceSnippet = "<Thickness x:Key=\"" + escapedKey + "\">" + escapedVal + "</Thickness>";
    } else if (aero::IsXamlCornerRadiusPropertyFor(tag, attrName)) {
        resourceSnippet = "<CornerRadius x:Key=\"" + escapedKey + "\">" + escapedVal + "</CornerRadius>";
    } else if (aero::IsXamlFloatPropertyFor(tag, attrName)) {
        resourceSnippet = "<Double x:Key=\"" + escapedKey + "\">" + escapedVal + "</Double>";
    } else {
        resourceSnippet = "<SolidColorBrush x:Key=\"" + escapedKey + "\" Color=\"" + escapedVal + "\"/>";
    }

    const std::string markupRef =
        (useDynamicResource ? "{DynamicResource " : "{StaticResource ") + std::string(cleanKey) + "}";
    if (!dom.SetAttributeInPlace(elemId, attrName, markupRef, outError)) {
        return false;
    }

    const std::int32_t resContainerId = EnsureDocumentResourcesContainer(dom, outError);
    if (resContainerId < 0) return false;
    return InsertMultilineChildClean(dom, resContainerId, resourceSnippet, /*atFront=*/false, outError);
}

bool XamlTemplateAndResourceService::ExtractElementToStyle(
    aero::XamlDomDocument& dom,
    std::int32_t elemId,
    std::string_view styleKey,
    std::string* outError) {
    const auto* el = dom.GetElement(elemId);
    const std::string_view cleanKey = TrimSv(styleKey);
    if (!el || cleanKey.empty()) {
        if (outError) *outError = "Invalid element or empty Style key";
        return false;
    }
    if (elemId == dom.RootElementId()) {
        if (outError) *outError = "Cannot extract root element into a Style";
        return false;
    }

    const std::string targetTag = el->localName.empty() ? el->rawName : el->localName;

    auto shouldExtractToStyle = [&](const aero::XamlDomAttribute& a) -> bool {
        if (a.rawName == "xmlns" || a.prefix == "xmlns" || a.prefix == "x" ||
            a.prefix == "d" || a.prefix == "mc") {
            return false;
        }
        if (a.localName == "Name" || a.localName == "Style" || a.localName == "Content" ||
            a.localName == "Text" || a.localName == "Header" || a.localName == "Value" ||
            a.localName == "Command" || a.localName == "ItemsSource") {
            return false;
        }
        if (a.localName.find('.') != std::string::npos) {
            return false; // Keep Grid.Row / Canvas.Left / DockPanel.Dock on instance
        }
        if (aero::IsXamlEventAttributeFor(targetTag, a.localName)) {
            return false;
        }
        return true;
    };

    std::vector<std::pair<std::string, std::string>> extractedAttrs;
    for (const auto& attr : el->attributes) {
        if (shouldExtractToStyle(attr)) {
            extractedAttrs.emplace_back(attr.rawName, attr.value);
        }
    }

    std::string styleSnippet =
        "<Style x:Key=\"" + aero::EncodeXmlAttributeValue(cleanKey, '"') +
        "\" TargetType=\"" + targetTag + "\">\n";
    for (const auto& [pName, pVal] : extractedAttrs) {
        styleSnippet += "    <Setter Property=\"" + aero::EncodeXmlAttributeValue(pName, '"') +
                        "\" Value=\"" + aero::EncodeXmlAttributeValue(pVal, '"') + "\"/>\n";
    }
    styleSnippet += "</Style>";

    // Remove extracted local attributes from element & attach Style reference first (before inserting <Root.Resources> shifts IDs)
    for (const auto& [pName, pVal] : extractedAttrs) {
        (void)pVal;
        (void)dom.RemoveAttributeInPlace(elemId, pName, nullptr);
    }
    if (!dom.SetAttributeInPlace(elemId, "Style", "{StaticResource " + std::string(cleanKey) + "}", outError)) {
        return false;
    }

    const std::int32_t resContainerId = EnsureDocumentResourcesContainer(dom, outError);
    if (resContainerId < 0) return false;
    return InsertMultilineChildClean(dom, resContainerId, styleSnippet, /*atFront=*/false, outError);
}

bool XamlTemplateAndResourceService::UpdateResourceValueInDom(
    aero::XamlDomDocument& dom,
    std::string_view resourceKey,
    std::string_view newValue,
    std::string* outError) {
    const std::string_view cleanKey = TrimSv(resourceKey);
    const std::string cleanVal(TrimSv(newValue));
    if (cleanKey.empty() || cleanVal.empty()) {
        if (outError) *outError = "Resource key and value must not be empty";
        return false;
    }
    for (const auto& el : dom.Elements()) {
        const auto k = dom.GetAttributeValue(el.id, "x:Key");
        if (!k || *k != cleanKey) continue;
        const std::string tag = el.localName.empty() ? el.rawName : el.localName;
        if (tag == "SolidColorBrush") {
            return dom.SetAttributeInPlace(el.id, "Color", cleanVal, outError);
        }
        if (dom.GetAttributeValue(el.id, "Value").has_value()) {
            return dom.SetAttributeInPlace(el.id, "Value", cleanVal, outError);
        }
        const std::string replacement =
            "<" + el.rawName + " x:Key=\"" + aero::EncodeXmlAttributeValue(cleanKey, '"') + "\">" +
            aero::EncodeXmlAttributeValue(cleanVal, '"') + "</" + el.rawName + ">";
        const std::int32_t parentId = el.parentId;
        if (parentId < 0) return false;
        const auto* pEl = dom.GetElement(parentId);
        if (!pEl) return false;
        std::size_t idx = 0u;
        for (std::size_t i = 0u; i < pEl->children.size(); ++i) {
            if (pEl->children[i] == el.id) { idx = i; break; }
        }
        if (!dom.RemoveElementInPlace(el.id, outError)) return false;
        const std::string reindented = xaml_ops::ReindentSnippetForParentInsertion(dom, parentId, idx, replacement, 4u);
        return xaml_ops::InsertChildAtIndexInPlace(dom, parentId, idx, reindented, 4u, outError);
    }
    if (outError) *outError = "Resource key not found in active XAML document";
    return false;
}

int XamlTemplateAndResourceService::CountResourceUsagesInDom(
    const aero::XamlDomDocument& dom,
    std::string_view resourceKey) {
    const std::string_view cleanKey = TrimSv(resourceKey);
    if (cleanKey.empty()) return 0;
    int count = 0;
    const std::string patStatic = "StaticResource " + std::string(cleanKey);
    const std::string patDyn = "DynamicResource " + std::string(cleanKey);
    for (const auto& el : dom.Elements()) {
        for (const auto& a : el.attributes) {
            if (a.value.find(patStatic) != std::string::npos ||
                a.value.find(patDyn) != std::string::npos) {
                ++count;
            }
        }
    }
    return count;
}

std::vector<XamlGradientStop> XamlTemplateAndResourceService::ParseGradientStopsSpec(std::string_view stopsSpec) {
    std::vector<XamlGradientStop> stops;
    std::size_t pos = 0u;
    while (pos < stopsSpec.size()) {
        std::size_t semi = stopsSpec.find(';', pos);
        if (semi == std::string_view::npos) semi = stopsSpec.size();
        const std::string_view item = TrimSv(stopsSpec.substr(pos, semi - pos));
        pos = semi + 1u;
        if (item.empty()) continue;

        const std::size_t colon = item.find(':');
        if (colon == std::string_view::npos) continue;
        const std::string offStr(TrimSv(item.substr(0u, colon)));
        const std::string colStr(TrimSv(item.substr(colon + 1u)));
        if (colStr.empty()) continue;

        XamlGradientStop st;
        st.offset = std::clamp(static_cast<float>(std::atof(offStr.c_str())), 0.0f, 1.0f);
        st.colorHex = colStr;
        stops.push_back(std::move(st));
    }
    std::sort(stops.begin(), stops.end(), [](const XamlGradientStop& a, const XamlGradientStop& b) {
        return a.offset < b.offset;
    });
    if (stops.size() < 2u) {
        stops = {
            XamlGradientStop{0.0f, "#FF2563EB"},
            XamlGradientStop{1.0f, "#FF06B6D4"},
        };
    }
    return stops;
}

std::string XamlTemplateAndResourceService::FormatGradientStopsSpec(const std::vector<XamlGradientStop>& stops) {
    std::string out;
    for (std::size_t i = 0u; i < stops.size(); ++i) {
        if (i > 0u) out.push_back(';');
        char buf[32]{};
        std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(stops[i].offset));
        out += buf;
        out.push_back(':');
        out += stops[i].colorHex;
    }
    return out;
}

bool XamlTemplateAndResourceService::SetGradientBrushOnElement(
    aero::XamlDomDocument& dom,
    std::int32_t elemId,
    std::string_view brushPropName,
    bool isRadial,
    float angleDeg,
    const std::vector<XamlGradientStop>& stops,
    std::string* outError) {
    const auto* el = dom.GetElement(elemId);
    const std::string_view cleanProp = TrimSv(brushPropName).empty() ? "Background" : TrimSv(brushPropName);
    if (!el) {
        if (outError) *outError = "Invalid element ID for gradient brush";
        return false;
    }
    const std::string rawOwnerTag = el->rawName;
    const std::string localOwnerTag = el->localName.empty() ? el->rawName : el->localName;
    const std::string propElemTag = rawOwnerTag + "." + std::string(cleanProp);
    const std::string localPropElemTag = localOwnerTag + "." + std::string(cleanProp);

    // 1. Remove inline attribute e.g. Background="#..." if present
    if (dom.FindAttribute(elemId, cleanProp) != nullptr) {
        (void)dom.RemoveAttributeInPlace(elemId, cleanProp, nullptr);
    }

    // 2. Remove existing `<Tag.Background>` property element if present
    if (const auto* refreshed = dom.GetElement(elemId)) {
        for (std::int32_t chId : refreshed->children) {
            const auto* ch = dom.GetElement(chId);
            if (ch && (ch->rawName == propElemTag || ch->localName == localPropElemTag)) {
                (void)dom.RemoveElementInPlace(chId, nullptr);
                break;
            }
        }
    }

    std::vector<XamlGradientStop> cleanStops = stops;
    if (cleanStops.size() < 2u) {
        cleanStops = {
            XamlGradientStop{0.0f, "#FF2563EB"},
            XamlGradientStop{1.0f, "#FF06B6D4"},
        };
    }
    std::sort(cleanStops.begin(), cleanStops.end(), [](const XamlGradientStop& a, const XamlGradientStop& b) {
        return a.offset < b.offset;
    });

    std::string brushXml = "<" + propElemTag + ">\n";
    if (isRadial) {
        brushXml += "    <RadialGradientBrush Center=\"0.5,0.5\" GradientOrigin=\"0.5,0.5\" RadiusX=\"0.5\" RadiusY=\"0.5\">\n";
    } else {
        const float rad = angleDeg * (kPi / 180.0f);
        const float dx = std::cos(rad) * 0.5f;
        const float dy = std::sin(rad) * 0.5f;
        const float sx = std::clamp(0.5f - dx, 0.0f, 1.0f);
        const float sy = std::clamp(0.5f - dy, 0.0f, 1.0f);
        const float ex = std::clamp(0.5f + dx, 0.0f, 1.0f);
        const float ey = std::clamp(0.5f + dy, 0.0f, 1.0f);
        brushXml += "    <LinearGradientBrush StartPoint=\"" + FormatFloatClean(sx, 3) + "," + FormatFloatClean(sy, 3) +
                    "\" EndPoint=\"" + FormatFloatClean(ex, 3) + "," + FormatFloatClean(ey, 3) + "\">\n";
    }

    for (const auto& st : cleanStops) {
        brushXml += "        <GradientStop Color=\"" + aero::EncodeXmlAttributeValue(st.colorHex, '"') +
                    "\" Offset=\"" + FormatFloatClean(st.offset, 3) + "\"/>\n";
    }

    brushXml += isRadial ? "    </RadialGradientBrush>\n" : "    </LinearGradientBrush>\n";
    brushXml += "</" + propElemTag + ">";

    return InsertMultilineChildClean(dom, elemId, brushXml, /*atFront=*/true, outError);
}

bool XamlTemplateAndResourceService::TryParseGradientBrushOnElement(
    const aero::XamlDomDocument& dom,
    std::int32_t elemId,
    std::string_view brushPropName,
    XamlGradientBrushSpec& outSpec) {
    const auto* el = dom.GetElement(elemId);
    if (!el) return false;

    const std::string_view cleanProp = TrimSv(brushPropName).empty() ? "Background" : TrimSv(brushPropName);
    const std::string rawPropTag = el->rawName + "." + std::string(cleanProp);
    const std::string localPropTag = (el->localName.empty() ? el->rawName : el->localName) + "." + std::string(cleanProp);

    const aero::XamlDomElement* brushEl = nullptr;
    for (std::int32_t chId : el->children) {
        const auto* ch = dom.GetElement(chId);
        if (!ch) continue;
        if (ch->rawName == rawPropTag || ch->localName == localPropTag) {
            for (std::int32_t gId : ch->children) {
                const auto* g = dom.GetElement(gId);
                if (!g) continue;
                const std::string gt = g->localName.empty() ? g->rawName : g->localName;
                if (gt == "LinearGradientBrush" || gt == "RadialGradientBrush") {
                    brushEl = g;
                    break;
                }
            }
            break;
        }
    }
    if (!brushEl) return false;

    outSpec = XamlGradientBrushSpec{};
    const std::string brushTag = brushEl->localName.empty() ? brushEl->rawName : brushEl->localName;
    outSpec.isRadial = (brushTag == "RadialGradientBrush");

    auto parsePointAttr = [&](std::string_view attrName, float& outX, float& outY) {
        if (const auto pv = dom.GetAttributeValue(brushEl->id, attrName)) {
            const std::size_t comma = pv->find(',');
            if (comma != std::string_view::npos) {
                const std::string xs(TrimSv(pv->substr(0u, comma)));
                const std::string ys(TrimSv(pv->substr(comma + 1u)));
                outX = static_cast<float>(std::atof(xs.c_str()));
                outY = static_cast<float>(std::atof(ys.c_str()));
            }
        }
    };

    if (!outSpec.isRadial) {
        parsePointAttr("StartPoint", outSpec.startX, outSpec.startY);
        parsePointAttr("EndPoint", outSpec.endX, outSpec.endY);
        const float dx = outSpec.endX - outSpec.startX;
        const float dy = outSpec.endY - outSpec.startY;
        float deg = std::atan2(dy, dx) * (180.0f / kPi);
        if (deg < 0.0f) deg += 360.0f;
        outSpec.angleDeg = deg;
    }

    for (std::int32_t chId : brushEl->children) {
        const auto* ch = dom.GetElement(chId);
        if (!ch) continue;
        const std::string ct = ch->localName.empty() ? ch->rawName : ch->localName;
        if (ct == "GradientStop") {
            XamlGradientStop st;
            if (const auto col = dom.GetAttributeValue(chId, "Color")) {
                st.colorHex = std::string(*col);
            }
            if (const auto off = dom.GetAttributeValue(chId, "Offset")) {
                const std::string os(*off);
                st.offset = std::clamp(static_cast<float>(std::atof(os.c_str())), 0.0f, 1.0f);
            }
            outSpec.stops.push_back(std::move(st));
        } else if (ct.find(".GradientStops") != std::string::npos) {
            for (std::int32_t subId : ch->children) {
                const auto* sub = dom.GetElement(subId);
                if (!sub) continue;
                if ((sub->localName.empty() ? sub->rawName : sub->localName) == "GradientStop") {
                    XamlGradientStop st;
                    if (const auto col = dom.GetAttributeValue(subId, "Color")) {
                        st.colorHex = std::string(*col);
                    }
                    if (const auto off = dom.GetAttributeValue(subId, "Offset")) {
                        const std::string os(*off);
                        st.offset = std::clamp(static_cast<float>(std::atof(os.c_str())), 0.0f, 1.0f);
                    }
                    outSpec.stops.push_back(std::move(st));
                }
            }
        }
    }

    return !outSpec.stops.empty();
}

} // namespace aero_studio
