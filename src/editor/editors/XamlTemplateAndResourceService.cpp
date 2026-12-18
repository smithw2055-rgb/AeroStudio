#include "aero_studio/editors/XamlTemplateAndResourceService.hpp"
#include "aero/compiler/XamlSchemaDef.hpp"
#include "XamlTemplateProject.hpp"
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

[[nodiscard]] const std::string* XamlBuffer(
    const std::filesystem::path& path, const std::unordered_map<std::string, std::string>& buffers) {
    if (buffers.empty()) return nullptr;
    const auto u8 = path.lexically_normal().generic_u8string();
    const auto it = buffers.find(std::string(reinterpret_cast<const char*>(u8.data()), u8.size()));
    return it == buffers.end() ? nullptr : &it->second;
}

[[nodiscard]] bool HasXamlSource(
    const std::filesystem::path& path, const std::unordered_map<std::string, std::string>& buffers) {
    std::error_code ec;
    return std::filesystem::is_regular_file(path, ec) || XamlBuffer(path, buffers) != nullptr;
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
    hasActiveDocument_ = false;
}

std::vector<std::string> XamlResourceGraphIndex::AllKeys() const {
    std::vector<std::string> keys;
    keys.reserve(entries_.size());
    std::unordered_set<std::string_view> seen;
    seen.reserve(entries_.size());
    for (const auto& e : entries_) {
        if (hasActiveDocument_ && e.scopeLabel == "Project") continue;
        if (seen.insert(e.key).second) {
            keys.push_back(e.key);
        }
    }
    return keys;
}

const XamlResourceEntry* XamlResourceGraphIndex::FindByKey(std::string_view key) const noexcept {
    // Rebuild emits imports in lookup order. Prefer explicitly indexed local documents as well.
    const XamlResourceEntry* fallback = nullptr;
    for (const auto& e : entries_) {
        if (hasActiveDocument_ && e.scopeLabel == "Project") continue;
        if (e.key == key) {
            if (e.scopeLabel == "Local") return &e;
            if (!fallback) fallback = &e;
        }
    }
    return fallback;
}

const XamlResourceEntry* XamlResourceGraphIndex::FindByIdentity(std::string_view identity) const noexcept {
    if (identity.empty()) return nullptr;
    for (const auto& entry : entries_) if (entry.sourceIdentity == identity) return &entry;
    return nullptr;
}

std::string XamlResourceGraphIndex::DocumentIdentity(const std::filesystem::path& path, std::string_view source) {
    if (path.empty() || source.empty()) return {};
    std::uint64_t revision = 14695981039346656037ull;
    for (const unsigned char byte : source) { revision ^= byte; revision *= 1099511628211ull; }
    return std::to_string(source.size()) + ":" + std::to_string(revision) + ":" + NormalizePathKey(path);
}

std::string XamlResourceGraphIndex::DefinitionIdentity(const std::filesystem::path& path,
    const aero::XamlDomDocument& dom, std::int32_t id, std::string_view docIdentity) {
    const auto* element = dom.GetElement(id);
    if (!element || path.empty()) return {};
    const auto* lexicalContainer = dom.GetElement(element->parentId);
    if (!lexicalContainer) return {};
    auto token = docIdentity.empty() ? DocumentIdentity(path, dom.SourceText()) : std::string(docIdentity);
    if (token.empty()) return {};
    return std::to_string(lexicalContainer->openTagSpan.startOffset) + ":" +
        std::to_string(element->fullSpan.startOffset) + ":" + std::to_string(element->fullSpan.endOffset) + ":" + token;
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
    if (scopeLabel == "Local") hasActiveDocument_ = true;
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

    const auto docIdentity = DocumentIdentity(absPath, dom.SourceText());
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
        entry.sourceIdentity = DefinitionIdentity(absPath, dom, el.id, docIdentity);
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
            if (const auto* buffer = XamlBuffer(filePath, unsavedBuffers)) {
                content = *buffer;
            } else {
                diskText = ReadUtf8File(filePath);
                content = diskText;
            }
        }
        if (content.empty() || !aero::XamlDomDocument::Parse(content, parsed, nullptr)) return;
        overrideDom = &parsed;
    }
    const auto& dom = *overrideDom;

    // Entries stay in resolution order: a dictionary's own definitions,
    // then its imports from last to first. The first visit to a shared
    // dictionary is thus the one with highest precedence, including cycles.
    const auto* root = dom.GetElement(dom.RootElementId());
    if (scopeLabel == "Merged" && (!root || root->localName != "ResourceDictionary")) {
        scopeLabel = "Project"; // A page is not an importable dictionary.
    }
    IndexParsedDocument(dom, scopeLabel, filePath, projectRoot);
    if (scopeLabel == "Project") return;

    for (auto it = dom.Elements().rbegin(); it != dom.Elements().rend(); ++it) {
        const auto& el = *it;
        if (el.localName != "ResourceDictionary") continue;
        if (const auto* parent = dom.GetElement(el.parentId)) {
            const std::string_view owner = parent->localName;
            constexpr std::string_view resources = ".Resources";
            if (owner != "ResourceDictionary.MergedDictionaries" &&
                (owner.size() < resources.size() || owner.substr(owner.size() - resources.size()) != resources)) {
                continue;
            }
        }
        const auto srcAttr = dom.GetAttributeValue(el.id, "Source");
        if (!srcAttr || srcAttr->empty()) continue;

        auto src = TrimSv(*srcAttr);
        constexpr std::string_view pack = "pack://application:,,,/";
        constexpr std::string_view component = ";component/";
        bool rooted = !src.empty() && (src.front() == '/' || src.front() == '\\');
        if (const auto pos = src.find(component); pos != std::string_view::npos) {
            src.remove_prefix(pos + component.size());
            rooted = true;
        } else if (StartsWithIgnoreCase(src, pack)) {
            src.remove_prefix(pack.size());
            rooted = true;
        }
        while (!src.empty() && (src.front() == '/' || src.front() == '\\')) src.remove_prefix(1u);
        if (src.empty()) continue;

        // Relative imports belong to the referring file. A missing sibling
        // must not silently fall back to a different, same-named project file.
        const auto relative = std::filesystem::u8path(src.begin(), src.end());
        std::filesystem::path resolved;
        if (!rooted && !filePath.empty()) {
            resolved = filePath.parent_path() / relative;
        } else if (!projectRoot.empty()) {
            resolved = projectRoot / relative;
            if (!HasXamlSource(resolved, unsavedBuffers)) resolved = projectRoot / "ui" / relative;
        }
        if (!resolved.empty() && HasXamlSource(resolved, unsavedBuffers)) {
            ScanDocumentAndMergedDictionaries(resolved.lexically_normal(), {}, "Merged", projectRoot,
                                              unsavedBuffers, visitedNormPaths);
        }
    }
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
    hasActiveDocument_ = !activeXamlPath.empty() || !activeXamlOverrideText.empty();
    if (hasActiveDocument_) {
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
        if (HasXamlSource(appPath, unsavedBuffers)) {
            ScanDocumentAndMergedDictionaries(appPath, {}, "App", projectRoot, unsavedBuffers, visited);
        }
    }

    // 3. Unreferenced files are searchable in the project browser only.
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

            ScanDocumentAndMergedDictionaries(it->path(), {}, "Project", projectRoot, unsavedBuffers, visited);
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

namespace {

using Dom = aero::XamlDomDocument;
using Node = aero::XamlDomElement;

std::string_view Local(const Node& node) {
    return node.localName.empty() ? node.rawName : node.localName;
}

const Node* Child(const Dom& dom, const Node& parent, std::string_view tag) {
    for (auto id : parent.children) {
        const auto* child = dom.GetElement(id);
        if (child && Local(*child) == tag) return child;
    }
    return nullptr;
}

const Node* ResourcesOf(const Dom& dom, const Node& owner) {
    if (Local(owner) == "ResourceDictionary") return &owner;
    const auto* property = Child(dom, owner, std::string(Local(owner)) + ".Resources");
    if (!property) return nullptr;
    if (auto* dict = Child(dom, *property, "ResourceDictionary")) return dict;
    return property;
}

// A resource browser may discover keys in unrelated documents or nested
// templates. It is not evidence that a particular element can use them.
// Walk only explicit imports from the lexical owner, with each referring
// file as the base URI. A failed read must not expose a lower-priority key.
struct ImportedDictionary {
    std::filesystem::path path;
    Dom doc;
};

bool InsideProject(const std::filesystem::path& root, const std::filesystem::path& path) {
    std::error_code ec;
    const auto relative = std::filesystem::relative(path, root, ec);
    return !ec && !relative.empty() && *relative.begin() != ".." && !relative.has_root_path();
}

std::string_view StaticKey(std::string_view value) {
    value = TrimSv(value);
    constexpr std::string_view prefix = "{StaticResource";
    if (value.size() <= prefix.size() || value.substr(0, prefix.size()) != prefix ||
        !std::isspace(static_cast<unsigned char>(value[prefix.size()])) || value.back() != '}') return {};
    auto key = TrimSv(value.substr(prefix.size(), value.size() - prefix.size() - 1));
    if (key.substr(0, 12) == "ResourceKey=") key = TrimSv(key.substr(12));
    return key.find_first_of("{},=\"'") == std::string_view::npos ? key : std::string_view{};
}

bool IsSimpleBrushKey(std::string_view key) {
    return !key.empty() &&
        key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") == std::string_view::npos;
}

struct TemplateLookup {
    const Dom& dom;
    const xaml_ops::TemplateProject* project = nullptr;
    std::string error;
    const Node* style = nullptr;
    const Node* destination = nullptr;
    const ImportedDictionary* source = nullptr;
    std::unordered_map<std::string, ImportedDictionary> imported;
    std::vector<const ImportedDictionary*> precedence;
    std::unordered_set<std::string> visiting;
    bool strictBrushLookup = false;
    std::vector<std::pair<std::string, std::string>> previewTypography;

    const Dom& authored() const { return source ? source->doc : dom; }

    const Node* fail(std::string message) {
        error = std::move(message);
        return nullptr;
    }

    bool reject(std::string message) {
        fail(std::move(message));
        return false;
    }

    bool collect(const Dom& doc, const Node& dict, const std::filesystem::path& file) {
        if (strictBrushLookup) {
            if (!dict.prefix.empty() || doc.FindAttribute(dict.id, "xml:base") ||
                (doc.FindAttribute(dict.id, "xmlns") &&
                 doc.GetAttributeValue(dict.id, "xmlns") != "http://schemas.microsoft.com/winfx/2006/xaml/presentation")) {
                return reject("Unsupported namespace or URI base in resource scope");
            }
            for (auto id : dict.children) {
                const auto* child = doc.GetElement(id);
                if (child && Local(*child) == "ResourceDictionary")
                    return reject("Use one explicit ResourceDictionary with Source merges");
            }
        }
        if (doc.FindAttribute(dict.id, "Source")) return reject("Cannot edit a Source-only resource container");
        const auto* merges = Child(doc, dict, "ResourceDictionary.MergedDictionaries");
        if (!merges) return true;
        if (!project || project->root.empty() || file.empty()) return reject("No active project for dictionary imports");
        if (visiting.size() >= 64) return reject("Resource dictionary import depth limit exceeded");
        for (const auto* p = merges; p; p = doc.GetElement(p->parentId)) {
            if (doc.FindAttribute(p->id, "xml:base")) return reject("Custom xml:base on dictionary import");
        }
        for (auto id : dict.children) {
            if (id != merges->id && Local(*doc.GetElement(id)) == Local(*merges)) {
                return reject("Ambiguous MergedDictionaries declaration");
            }
        }
        for (auto it = merges->children.rbegin(); it != merges->children.rend(); ++it) {
            const auto* link = doc.GetElement(*it);
            auto uri = TrimSv(doc.GetAttributeValue(*it, "Source").value_or(""));
            constexpr std::string_view pack = "pack://application:,,,/";
            if (StartsWithIgnoreCase(uri, pack)) uri.remove_prefix(pack.size() - 1);
            if (!link || Local(*link) != "ResourceDictionary" || !link->children.empty() ||
                doc.FindAttribute(*it, "xml:base") || uri.empty() ||
                uri.find_first_of(":{}?#%;") != std::string_view::npos ||
                uri.substr(0, 2) == "//" || uri.substr(0, 2) == "\\\\") {
                return reject("Unsupported dictionary source; expected a local XAML file");
            }
            const bool rooted = uri.front() == '/' || uri.front() == '\\';
            if (rooted) uri.remove_prefix(1);
            auto relative = std::filesystem::u8path(uri.begin(), uri.end());
            if (relative.has_root_path() || relative.extension() != ".xaml") return reject("Expected a XAML dictionary");
            auto path = ((rooted ? project->root : file.parent_path()) / relative).lexically_normal();
            if (rooted && InsideProject(project->root, path) && !HasXamlSource(path, project->buffers)) {
                path = (project->root / "ui" / relative).lexically_normal();
            }
            if (!InsideProject(project->root, path)) return reject("Dictionary is outside the active project");
            const auto key = NormalizePathKey(path);
            if (key == NormalizePathKey(project->active) || visiting.count(key)) return reject("Cyclic dictionary import");
            const auto [entry, added] = imported.try_emplace(key);
            auto& loaded = entry->second;
            if (added) {
                loaded.path = path;
                const auto* buffer = XamlBuffer(path, project->buffers);
                if (!buffer) {
                    for (const auto& [name, text] : project->buffers) {
                        if (NormalizePathKey(std::filesystem::u8path(name)) == key) { buffer = &text; break; }
                    }
                }
                const auto disk = !buffer || strictBrushLookup ? ReadUtf8File(path) : std::string{};
                if (strictBrushLookup && buffer && *buffer != disk)
                    return reject("Save the imported dictionary before referencing it: " + std::string(uri));
                if (!Dom::Parse(buffer ? *buffer : disk, loaded.doc, nullptr)) {
                    return reject("Unreadable or invalid resource dictionary: " + std::string(uri));
                }
            }
            const auto* root = loaded.doc.GetElement(loaded.doc.RootElementId());
            if (!root || Local(*root) != "ResourceDictionary" || loaded.doc.FindAttribute(root->id, "x:Class") ||
                loaded.doc.FindAttribute(root->id, "xml:base")) return reject("Unsupported resource dictionary root");
            if (std::find(precedence.begin(), precedence.end(), &loaded) != precedence.end()) continue;
            precedence.push_back(&loaded);
            visiting.insert(key);
            if (!collect(loaded.doc, *root, loaded.path)) return false;
            visiting.erase(key);
        }
        return true;
    }

    const Node* direct(const Dom& doc, const Node& resources, std::string_view key, bool implicit = false) {
        const Node* found = nullptr;
        for (auto id : resources.children) {
            const auto* entry = doc.GetElement(id);
            if (!entry) continue;
            const auto k = doc.GetAttributeValue(id, "x:Key");
            if (strictBrushLookup) {
                // The compiler also accepts bare / aliased Key and normalizes markup-valued
                // keys. Refuse unproven normalization rather than resolving an outer brush.
                for (const auto& attr : entry->attributes) {
                    if (attr.localName != "Key" || attr.prefix == "xmlns") continue;
                    const auto normalized = TrimSv(attr.value);
                    if (!IsSimpleBrushKey(normalized) ||
                        (normalized == key && (attr.rawName != "x:Key" || normalized != attr.value)))
                        return fail("An aliased, computed, or noncanonical resource key blocks safe lookup");
                }
                if (!k) {
                    std::string implicitKey;
                    if (Local(*entry) == "Style") {
                        implicitKey = UnwrapTargetType(doc.GetAttributeValue(id, "TargetType").value_or(""));
                    } else if (Local(*entry) == "DataTemplate" || Local(*entry) == "HierarchicalDataTemplate") {
                        implicitKey = UnwrapTargetType(doc.GetAttributeValue(id, "DataType")
                            .value_or(doc.GetAttributeValue(id, "x:DataType").value_or("")));
                    }
                    if (!implicitKey.empty() && !IsSimpleBrushKey(implicitKey))
                        return fail("A computed implicit Style or DataTemplate key blocks safe lookup");
                    if (implicitKey == key) return fail("An implicit Style or DataTemplate shadows that Brush key");
                }
            }
            if (implicit) {
                if (Local(*entry) != "Style" || k ||
                    UnwrapTargetType(doc.GetAttributeValue(id, "TargetType").value_or("")) != key) continue;
            } else if (!k || *k != key) continue;
            if (found) return fail("Ambiguous template or style resource: " + std::string(key));
            found = entry;
        }
        return found;
    }

    const Node* lookup(const Node& origin, std::string_view key, bool implicit = false) {
        for (auto* owner = &origin; owner; owner = dom.GetElement(owner->parentId)) {
            const auto* resources = ResourcesOf(dom, *owner);
            if (!resources) continue;
            if (dom.FindAttribute(resources->id, "Source")) return fail("Cannot copy from a Source-only container");
            // A property accepts one dictionary. Do not guess which duplicate
            // declaration an incomplete document intends to keep.
            if (resources != owner) {
                const auto* property = Child(dom, *owner, std::string(Local(*owner)) + ".Resources");
                if ((property != resources && property->children.size() != 1u) ||
                    std::count_if(owner->children.begin(), owner->children.end(), [&](auto id) {
                        return Local(*dom.GetElement(id)) == Local(*property);
                    }) != 1) return fail("Ambiguous resource declaration");
            }
            precedence.clear();
            if (strictBrushLookup && !collect(dom, *resources, project ? project->active : std::filesystem::path{}))
                return nullptr;
            auto* found = direct(dom, *resources, key, implicit);
            if (found || !error.empty()) return found;
            if (!strictBrushLookup && !collect(dom, *resources, project ? project->active : std::filesystem::path{}))
                return nullptr;
            for (const auto* dict : precedence) {
                found = direct(dict->doc, *dict->doc.GetElement(dict->doc.RootElementId()), key, implicit);
                if (!error.empty()) return nullptr;
                if (found) {
                    if (implicit) return fail("Use an explicit style key to copy an imported template");
                    source = dict;
                    destination = resources;
                    return found;
                }
            }
        }
        return implicit ? nullptr : fail("Template or style resource not found: " + std::string(key));
    }

    const Node* reference(const Node& origin, std::string_view value) {
        if (source) return fail("Cannot detach a template referenced indirectly by an imported style");
        const auto key = StaticKey(value);
        return key.empty() ? fail("Expected a simple StaticResource or an inline template") : lookup(origin, key);
    }

    const Node* property(const Node& owner, std::string_view name) {
        const auto& doc = authored();
        const auto value = doc.GetAttributeValue(owner.id, name);
        const auto* prop = Child(doc, owner, std::string(Local(owner)) + "." + std::string(name));
        if (!prop) return value ? reference(owner, *value) : nullptr;
        if (value || prop->children.size() != 1) return fail("Ambiguous inline property: " + std::string(name));
        return doc.GetElement(prop->children.front());
    }

    // For non-mutating preview only. References within an imported Style
    // must bind to an earlier key declared in that dictionary; do not guess
    // a sibling dictionary, a future key or a dynamically computed resource.
    const Node* contentPreviewValue(const Node& owner, std::string_view name) {
        if (!source) return property(owner, name);
        const auto& doc = authored();
        const auto value = doc.GetAttributeValue(owner.id, name);
        const auto* child = Child(doc, owner, std::string(Local(owner)) + "." + std::string(name));
        if (child) return !value && child->children.size() == 1u
            ? doc.GetElement(child->children.front()) : fail("Ambiguous content template property");
        if (!value) return nullptr;
        const auto key = StaticKey(*value);
        if (key.empty()) return fail("Expected a simple, earlier content resource");
        const auto* dict = doc.GetElement(doc.RootElementId());
        const auto* result = dict ? direct(doc, *dict, key) : nullptr;
        if (!result || result->id >= owner.id) return fail("Content resource is not earlier in this dictionary");
        return result;
    }

    const Node* resolvePreviewTemplate(std::int32_t id, std::string_view name,
                                       std::string_view kind) {
        const auto* owner = dom.GetElement(id);
        if (!owner) return nullptr;
        if (const auto* result = property(*owner, name))
            return Local(*result) == kind ? result : nullptr;
        if (!error.empty()) return nullptr;
        std::unordered_set<const Node*> visited;
        for (auto* current = property(*owner, "Style"); current && error.empty() && visited.size() < 32u;
             current = contentPreviewValue(*current, "BasedOn")) {
            if (Local(*current) != "Style" || !visited.insert(current).second) break;
            const auto& doc = authored();
            const auto* setters = Child(doc, *current, "Style.Setters");
            if (!setters) setters = current;
            const Node* picked = nullptr;
            for (const auto setterId : setters->children) {
                const auto* setter = doc.GetElement(setterId);
                if (!setter || Local(*setter) != "Setter") continue;
                const auto targetProperty = doc.GetAttributeValue(setterId, "Property").value_or("");
                const auto leaf = targetProperty.substr(targetProperty.rfind('.') + 1u);
                if (name == "Template" && (leaf == "Foreground" || leaf == "FontSize" ||
                    leaf == "FontWeight" || leaf == "FontStyle")) {
                    auto value = doc.GetAttributeValue(setterId, "Value").value_or("");
                    if (leaf == "Foreground" && source && !StaticKey(value).empty()) {
                        const auto* dict = doc.GetElement(doc.RootElementId());
                        const auto* brush = dict ? direct(doc, *dict, StaticKey(value)) : nullptr;
                        if (brush && Local(*brush) == "SolidColorBrush" && brush->id < setterId &&
                            !doc.FindAttribute(brush->id, "Opacity")) {
                            value = doc.GetAttributeValue(brush->id, "Color").value_or("");
                        }
                    }
                    if (!value.empty() && value.front() != '{' &&
                        std::none_of(previewTypography.begin(), previewTypography.end(),
                            [&](const auto& entry) { return entry.first == leaf; })) {
                        previewTypography.emplace_back(leaf, value);
                    }
                }
                if (leaf != name) continue;
                if (picked) return nullptr;
                picked = setter;
            }
            if (picked) {
                const auto* result = contentPreviewValue(*picked, "Value");
                return result && Local(*result) == kind ? result : nullptr;
            }
        }
        return nullptr;
    }

    // The copy is inserted into the very dictionary that imported it. Keep a
    // StaticResource only if its earlier, same-file declaration is still the
    // winner after that move. Do not copy or silently rebind a private brush.
    bool checkDependency(const Node& unit, std::string_view key) {
        if (key.empty()) return reject("Cannot prove a nested or computed resource reference");
        const auto& doc = authored();
        const auto* declared = direct(doc, *doc.GetElement(doc.RootElementId()), key);
        if (!declared || declared->id >= unit.id || direct(dom, *destination, key) || !error.empty()) {
            return reject("Missing or shadowed imported dependency: " + std::string(key));
        }
        for (const auto* dict : precedence) {
            if (dict == source) return true;
            if (direct(dict->doc, *dict->doc.GetElement(dict->doc.RootElementId()), key) || !error.empty()) break;
        }
        return reject("Imported dependency would resolve differently: " + std::string(key));
    }

    bool prepareCopy(const Node& unit, std::vector<aero::XamlTextPatch>& changes) {
        const auto& doc = authored();
        if (unit.parentId != doc.RootElementId()) return reject("Only dictionary-level resources can cross files");
        const auto* root = doc.GetElement(doc.RootElementId());
        std::string inherited;
        for (const auto& attr : root->attributes) {
            if (attr.rawName != "xmlns" && attr.prefix != "xmlns" && attr.rawName != "xml:space" &&
                attr.rawName != "xml:lang" && attr.rawName != "mc:Ignorable") continue;
            if (doc.FindAttribute(unit.id, attr.rawName)) continue;
            const Node* owner = destination;
            while (owner && !dom.FindAttribute(owner->id, attr.rawName)) owner = dom.GetElement(owner->parentId);
            if (owner && dom.GetAttributeValue(owner->id, attr.rawName) == attr.value) continue;
            inherited += " " + attr.rawName + "=\"" + aero::EncodeXmlAttributeValue(attr.value) + "\"";
        }
        if (!inherited.empty()) {
            changes.push_back({unit.openTagAttrInsertOffset - unit.fullSpan.startOffset, 0u, std::move(inherited)});
        }

        const auto isUri = [](std::string_view name) {
            const auto leaf = name.substr(name.rfind('.') + 1);
            return leaf == "Source" || leaf == "ImageSource" || leaf == "UriSource" || leaf == "NavigateUri";
        };
        for (auto id = unit.id; ; ++id) {
            const auto* node = doc.GetElement(id);
            if (!node || node->fullSpan.startOffset >= unit.fullSpan.endOffset) break;
            const auto tag = Local(*node);
            if (tag == "ResourceDictionary" || tag == "StaticResource" || tag == "DynamicResource" ||
                tag == "StaticResourceExtension" || tag == "DynamicResourceExtension" || tag == "ThemeResource" ||
                tag == "EventSetter" || tag == "Style.BasedOn" || isUri(tag) ||
                (tag == "Setter" && isUri(doc.GetAttributeValue(id, "Property").value_or("")))) {
                return reject("Unsupported resource or URI property in an imported template");
            }
            for (const auto& attr : node->attributes) {
                const auto value = TrimSv(attr.value);
                if (attr.rawName == "xml:base" || attr.rawName == "BasedOn" ||
                    value.find("{DynamicResource") != std::string_view::npos ||
                    value.find("{ThemeResource") != std::string_view::npos ||
                    (attr.localName == "FontFamily" && value.find_first_of("/\\#") != std::string_view::npos)) {
                    return reject("Imported template uses inheritance, dynamic resources or a custom URI base");
                }
                if (value.find("{StaticResource") != std::string_view::npos &&
                    !checkDependency(unit, StaticKey(value))) return false;
                if (!isUri(attr.localName) || value.empty() || value.front() == '{' || value.front() == '/' ||
                    StartsWithIgnoreCase(value, "pack://application:,,,/")) continue;
                if (value.find_first_of(":?#%;") != std::string_view::npos ||
                    !((tag == "Image" && attr.localName == "Source") ||
                      (tag == "ImageBrush" && attr.localName == "ImageSource") ||
                      (tag == "BitmapImage" && attr.localName == "UriSource"))) {
                    return reject("Unsupported relative URI in imported template");
                }
                auto relative = std::filesystem::u8path(value.begin(), value.end());
                if (relative.has_root_path()) return reject("Unsupported image path");
                const auto asset = (source->path.parent_path() / relative).lexically_normal();
                if (!InsideProject(project->root, asset)) return reject("Image is outside the active project");
                const auto path = asset.lexically_relative(project->active.parent_path()).generic_u8string();
                if (path.empty()) return reject("Cannot rebase an imported image path");
                changes.push_back({attr.valueInnerSpan.startOffset - unit.fullSpan.startOffset,
                    attr.valueInnerSpan.Length(), aero::EncodeXmlAttributeValue(
                        std::string_view(reinterpret_cast<const char*>(path.data()), path.size()), attr.quoteChar)});
            }
        }
        return true;
    }

    const Node* resolve(std::int32_t id, bool item) {
        const auto* control = dom.GetElement(id);
        if (!control) return fail("Invalid template target");
        const std::string_view prop = item ? "ItemTemplate" : "Template";
        const auto* result = property(*control, prop);
        if (!result && error.empty()) {
            style = property(*control, "Style");
            if (!style && error.empty()) style = lookup(*control, Local(*control), true);
            std::unordered_set<std::int32_t> visited;
            for (auto* current = style; current; current = property(*current, "BasedOn")) {
                if (Local(*current) != "Style" || !visited.insert(current->id).second) {
                    return fail("Invalid style or cyclic BasedOn reference");
                }
                const auto& doc = authored();
                if (source && (current != style || doc.FindAttribute(current->id, "BasedOn") ||
                               Child(doc, *current, "Style.BasedOn"))) {
                    return fail("Cannot copy an inherited style across resource dictionaries");
                }
                const auto* list = Child(doc, *current, "Style.Setters");
                if (!list) list = current;
                for (auto setterId : list->children) {
                    auto* setter = doc.GetElement(setterId);
                    if (!setter || Local(*setter) != "Setter") continue;
                    const auto name = doc.GetAttributeValue(setterId, "Property").value_or("");
                    if (name.substr(name.rfind('.') + 1) != prop) continue;
                    if (result) return fail("Ambiguous template setter");
                    result = property(*setter, "Value");
                    if (source && &doc == &dom) return fail("Cannot detach an imported template from a local style");
                    if (!result) return fail("Cannot resolve template setter value");
                }
                if (result) break;
            }
        }
        if (result && Local(*result) != (item ? "DataTemplate" : "ControlTemplate")) {
            return fail("Unexpected template resource type");
        }
        return result;
    }
};

// Detached byte-range edits keep comments, whitespace, binding syntax and
// custom properties intact. Offsets are relative to the original unit.
std::string CopyWithKey(const Dom& dom, const Node& node, const std::string& key,
                        std::vector<aero::XamlTextPatch> changes = {}) {
    const auto& span = node.fullSpan;
    if (const auto* attr = dom.FindAttribute(node.id, "x:Key")) {
        changes.push_back({attr->valueInnerSpan.startOffset - span.startOffset, attr->valueInnerSpan.Length(),
                           aero::EncodeXmlAttributeValue(key, attr->quoteChar)});
    } else {
        changes.push_back({node.openTagAttrInsertOffset - span.startOffset, 0u,
                           " x:Key=\"" + aero::EncodeXmlAttributeValue(key) + "\""});
    }
    return Dom::ApplyPatches(std::string_view(dom.SourceText()).substr(span.startOffset, span.Length()),
                             std::move(changes));
}

std::string DefaultItemTemplate(std::string_view key) {
    return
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
}

bool EditTemplate(Dom& dom, std::int32_t id, bool item, std::string_view requestedKey,
                  std::int32_t* outId, std::string* outError, XamlTemplateAndResourceService::TemplateEdit mode,
                  const xaml_ops::TemplateProject* project = nullptr) {
    if (outId) *outId = -1;
    auto fail = [&](std::string message) {
        if (outError) *outError = std::move(message);
        return false;
    };
    TemplateLookup lookup{dom, project};
    const auto* tpl = lookup.resolve(id, item);
    if (!lookup.error.empty()) return fail(lookup.error);
    if (!tpl && mode == XamlTemplateAndResourceService::TemplateEdit::Copy) {
        return fail("No authored template found. Use Create New Template to generate a starter.");
    }
    if (tpl && mode == XamlTemplateAndResourceService::TemplateEdit::Create) {
        return fail("A template already exists. Use Edit Copy instead.");
    }

    const auto& target = *dom.GetElement(id);
    const std::string tag(Local(target));
    std::string property = item ? "ItemTemplate" : "Template";
    auto* source = tpl;
    const auto& authored = lookup.authored();
    const Node* container = nullptr;
    const Node* removeProperty = nullptr;
    if (tpl) {
        // A style-local template needs its original setters, resources, BasedOn
        // and triggers. Copy the style as a unit, not just the template body.
        for (auto* p = authored.GetElement(tpl->parentId); p; p = authored.GetElement(p->parentId)) {
            if (Local(*p) == "Style") {
                if (p != lookup.style) return fail("Cannot detach a template inherited from a different style");
                source = p;
                property = "Style";
                break;
            }
            if (p == &target || Local(*p) == "ResourceDictionary" ||
                Local(*p).find(".Resources") != std::string_view::npos) break;
        }
        auto* parent = authored.GetElement(source->parentId);
        if (lookup.source) {
            container = lookup.destination;
        } else if (parent && parent->parentId == id && Local(*parent) == tag + "." + property) {
            // Inline definitions can't coexist with the new property attribute.
            if (!parent->attributes.empty()) return fail("Cannot detach a property with local namespace declarations");
            removeProperty = parent;
        } else {
            container = parent;
            if (!container || (Local(*container) != "ResourceDictionary" &&
                Local(*container).find(".Resources") == std::string_view::npos)) {
                return fail("Unsupported template declaration scope");
            }
        }
    }
    if (!container) {
        for (auto* p = &target; p && !container; p = dom.GetElement(p->parentId)) container = ResourcesOf(dom, *p);
    }
    if (container && dom.FindAttribute(container->id, "Source")) return fail("Cannot insert into an external resource dictionary");

    std::string base(TrimSv(requestedKey));
    if (base.empty()) base = std::string(dom.GetAttributeValue(id, "x:Name").value_or(tag)) +
        (item ? "ItemTemplate" : (property == "Style" ? "TemplateStyle" : "Template"));
    if (base.empty() || base.find_first_of("{},=\"'\r\n\t") != std::string::npos) return fail("Invalid template key");
    std::unordered_set<std::string> keys;
    for (const auto& node : dom.Elements()) {
        if (auto k = dom.GetAttributeValue(node.id, "x:Key")) keys.emplace(*k);
    }
    // A local key must not shadow a sibling's existing imported reference.
    if (project) {
        for (const auto& k : project->resources.AllKeys()) keys.emplace(k);
    }
    for (const auto& [path, loaded] : lookup.imported) {
        for (const auto& node : loaded.doc.Elements()) {
            if (auto k = loaded.doc.GetAttributeValue(node.id, "x:Key")) keys.emplace(*k);
        }
    }
    std::string key = base;
    for (int i = 2; keys.count(key); ++i) key = base + std::to_string(i);

    std::string xml;
    if (source) {
        std::vector<aero::XamlTextPatch> changes;
        if (lookup.source && !lookup.prepareCopy(*source, changes)) return fail(lookup.error);
        xml = CopyWithKey(authored, *source, key, std::move(changes));
    } else if (item) {
        xml = DefaultItemTemplate(key);
    } else {
        Dom starter;
        if (!Dom::Parse(XamlTemplateAndResourceService::SynthesizeDefaultControlTemplate(tag), starter, outError)) return false;
        for (const auto& node : starter.Elements()) {
            if (Local(node) == "ControlTemplate") { xml = CopyWithKey(starter, node, key); break; }
        }
        if (xml.empty()) return fail("Missing starter template");
    }

    Dom working = dom;
    if (removeProperty && !working.RemoveElementInPlace(removeProperty->id, outError)) return false;
    if (!working.SetAttributeInPlace(id, property, "{StaticResource " + key + "}", outError)) return false;
    auto parentId = container ? container->id : EnsureDocumentResourcesContainer(working, outError);
    if (container && removeProperty && container->id > removeProperty->id) {
        return fail("Resources must precede the inline template");
    }
    if (parentId < 0 || !working.InsertChildInPlace(parentId, xml, 4u, outError)) return false;
    const auto* parent = working.GetElement(parentId);
    if (!parent || parent->children.empty()) return fail("Cannot locate inserted template");
    const auto clone = parent->children.back();
    const auto templateId = clone + (tpl ? tpl->id - source->id : 0);
    const auto* created = working.GetElement(templateId);
    if (!created || Local(*created) != (item ? "DataTemplate" : "ControlTemplate") ||
        working.GetAttributeValue(clone, "x:Key") != key) return fail("Cannot verify copied template");
    dom = std::move(working);
    if (outId) *outId = templateId;
    return true;
}

} // namespace

std::optional<xaml_ops::TemplateSite> xaml_ops::TemplateProject::Locate(
    const Dom& dom, std::int32_t id, bool item, std::string* outError) const {
    try {
        TemplateLookup lookup{dom, this};
        const auto* resolved = lookup.resolve(id, item);
        if (!resolved || !lookup.error.empty()) {
            if (outError) *outError = lookup.error.empty() ? "No authored template found for this control." : lookup.error;
            return std::nullopt;
        }
        return TemplateSite{lookup.source ? lookup.source->path : active, resolved->id, lookup.authored().SourceText()};
    } catch (const std::filesystem::filesystem_error&) {
        if (outError) *outError = "Cannot resolve the template's dictionary path.";
        return std::nullopt;
    }
}

std::optional<xaml_ops::TemplateSite> xaml_ops::TemplateProject::LocateContent(
    const Dom& dom, std::int32_t id) const {
    try {
        TemplateLookup lookup{dom, this};
        const auto* result = lookup.resolvePreviewTemplate(id, "ContentTemplate", "DataTemplate");
        if (result && lookup.error.empty())
            return TemplateSite{lookup.source ? lookup.source->path : active, result->id, lookup.authored().SourceText()};
    } catch (const std::filesystem::filesystem_error&) {
    }
    return std::nullopt;
}

std::optional<xaml_ops::TemplateSite> xaml_ops::TemplateProject::LocatePreviewControlTemplate(
    const Dom& dom, std::int32_t id) const {
    try {
        TemplateLookup lookup{dom, this};
        const auto* result = lookup.resolvePreviewTemplate(id, "Template", "ControlTemplate");
        if (result && lookup.error.empty())
            return TemplateSite{lookup.source ? lookup.source->path : active, result->id,
                lookup.authored().SourceText(), std::move(lookup.previewTypography)};
    } catch (const std::filesystem::filesystem_error&) {
    }
    return std::nullopt;
}

bool xaml_ops::TemplateProject::Edit(
    Dom& dom, std::int32_t id, bool item, std::string_view key, std::int32_t* outId,
    std::string* outError, XamlTemplateAndResourceService::TemplateEdit mode) const {
    try {
        return EditTemplate(dom, id, item, key, outId, outError, mode, this);
    } catch (const std::filesystem::filesystem_error&) {
        if (outError) *outError = "Cannot resolve an imported template path";
        return false;
    }
}

std::int32_t XamlTemplateAndResourceService::ResolveAuthoredTemplate(
    const aero::XamlDomDocument& dom, std::int32_t targetId, bool itemTemplate, std::string* outError) {
    TemplateLookup lookup{dom};
    const auto* tpl = lookup.resolve(targetId, itemTemplate);
    if (outError) *outError = lookup.error;
    return tpl ? tpl->id : -1;
}

bool XamlTemplateAndResourceService::InjectControlTemplateCopy(
    aero::XamlDomDocument& dom, std::int32_t targetId, std::string_view key,
    std::int32_t* outId, std::string* outError, TemplateEdit mode) {
    return EditTemplate(dom, targetId, false, key, outId, outError, mode);
}

bool XamlTemplateAndResourceService::InjectDataTemplateCopy(
    aero::XamlDomDocument& dom, std::int32_t targetId, std::string_view key,
    std::int32_t* outId, std::string* outError, TemplateEdit mode) {
    return EditTemplate(dom, targetId, true, key, outId, outError, mode);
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

namespace {

bool ResourceError(std::string* outError, std::string message) {
    if (outError) *outError = std::move(message);
    return false;
}

bool CanExtractKey(const Dom& dom, std::string_view key, std::string* outError) {
    if (key.empty() || key.find_first_of("{},=\"'\r\n\t") != std::string_view::npos)
        return ResourceError(outError, "Invalid resource key");
    for (const auto& node : dom.Elements()) {
        if (dom.GetAttributeValue(node.id, "x:Key") == key)
            return ResourceError(outError, "Resource key already in use: " + std::string(key));
    }
    return true;
}

// Generated references and their definitions must be committed together.
// A Resources property with an explicit ResourceDictionary is not itself
// the dictionary: adding a sibling there would break the property.
bool FinishExtraction(Dom& dom, Dom& working, const Node* destination,
                      std::string_view snippet, std::string* outError) {
    const auto* root = working.GetElement(working.RootElementId());
    if (!root) return ResourceError(outError, "Missing document root");
    if (!destination) destination = ResourcesOf(working, *root);
    const auto container = destination ? destination->id : EnsureDocumentResourcesContainer(working, outError);
    if (container < 0) return false;
    if (working.FindAttribute(container, "Source"))
        return ResourceError(outError, "Cannot insert into an external resource dictionary");
    if (!InsertMultilineChildClean(working, container, snippet, false, outError)) return false;
    dom = std::move(working);
    return true;
}

std::string_view LiteralResourceType(std::string_view tag, std::string_view property) {
    // Use the declared type, never the first character of a literal (e.g. Text="#1").
    if (property.empty() || property.find_first_of(":.") != std::string_view::npos ||
        property == "Name" || property == "Style" || property == "xmlns" ||
        aero::IsXamlEventAttributeFor(tag, property)) return {};
    if (property == "Color") return "Color";
    if (aero::IsXamlBrushPropertyFor(tag, property)) return "SolidColorBrush";
    if (aero::IsXamlThicknessPropertyFor(tag, property)) return "Thickness";
    if (aero::IsXamlCornerRadiusPropertyFor(tag, property)) return "CornerRadius";
    if (aero::IsXamlFloatPropertyFor(tag, property)) return "sys:Double";
    if (aero::IsXamlIntPropertyFor(tag, property)) return "sys:Int32";
    if (aero::IsXamlBoolPropertyFor(tag, property)) return "sys:Boolean";
    if (property == "Text" || property == "Content" || property == "Header" ||
        property == "Title" || property == "ToolTip" || property == "Placeholder") return "sys:String";
    if (const auto* schema = aero::ActiveXamlSemanticSchema()) {
        const auto* info = schema->FindProperty(tag, property);
        if (info && info->writable && info->kind == aero::XamlSemanticPropKind::String) return "sys:String";
    }
    return {};
}

} // namespace

bool XamlTemplateAndResourceService::ExtractAttributeToResource(
    aero::XamlDomDocument& dom,
    std::int32_t elemId,
    std::string_view attrName,
    std::string_view resourceKey,
    bool useDynamicResource,
    std::string* outError) {
    const auto* el = dom.GetElement(elemId);
    const std::string key(TrimSv(resourceKey));
    if (!el) return ResourceError(outError, "Invalid element");
    if (!CanExtractKey(dom, key, outError)) return false;
    const auto value = dom.GetAttributeValue(elemId, attrName).value_or("");
    const auto literal = TrimSv(value);
    if (literal.empty() || literal.front() == '{')
        return ResourceError(outError, "Only local literal values can be extracted, not bindings or resource references");
    const std::string type(LiteralResourceType(Local(*el), attrName));
    if (type.empty()) return ResourceError(outError, "Unsupported resource property: " + std::string(attrName));
    // The compiler trims text resources and maps invalid numeric values (including Auto) to zero.
    if (type == "sys:String" && (value != literal || value.find_first_of("\r\n") != std::string_view::npos))
        return ResourceError(outError, "Extracting this string would change its whitespace");
    if (type == "sys:Double" || type == "sys:Int32") {
        const std::string text(literal);
        char* end = nullptr;
        if (type == "sys:Int32") (void)std::strtol(text.c_str(), &end, 10);
        else if (!std::isfinite(std::strtof(text.c_str(), &end))) end = nullptr;
        if (end != text.c_str() + text.size()) return ResourceError(outError, "Expected a numeric literal");
    }
    if (type == "sys:Boolean" && !((literal.size() == 4 && StartsWithIgnoreCase(literal, "true")) ||
        (literal.size() == 5 && StartsWithIgnoreCase(literal, "false"))))
        return ResourceError(outError, "Expected True or False");
    const std::string encoded = aero::EncodeXmlAttributeValue(literal);
    std::string snippet = "<" + type + " x:Key=\"" + aero::EncodeXmlAttributeValue(key) + "\"";
    if (type.rfind("sys:", 0) == 0) snippet += " xmlns:sys=\"clr-namespace:System;assembly=mscorlib\"";
    snippet += type == "SolidColorBrush" ? " Color=\"" + encoded + "\"/>" : ">" + encoded + "</" + type + ">";

    Dom working = dom;
    const auto ref = (useDynamicResource ? "{DynamicResource " : "{StaticResource ") + key + "}";
    if (!working.SetAttributeInPlace(elemId, attrName, ref, outError)) return false;
    return FinishExtraction(dom, working, nullptr, snippet, outError);
}

bool XamlTemplateAndResourceService::ExtractElementToStyle(
    aero::XamlDomDocument& dom,
    std::int32_t elemId,
    std::string_view styleKey,
    std::string* outError) {
    const auto* el = dom.GetElement(elemId);
    const std::string key(TrimSv(styleKey));
    if (!el || elemId == dom.RootElementId() || !el->prefix.empty())
        return ResourceError(outError, "Select a non-root, built-in element to extract a style");
    if (!CanExtractKey(dom, key, outError)) return false;
    const std::string tag(Local(*el));
    if (Child(dom, *el, tag + ".Style"))
        return ResourceError(outError, "Extract the inline style separately before creating a derived style");
    const auto style = dom.GetAttributeValue(elemId, "Style");
    const Node* destination = nullptr;
    TemplateLookup lookup{dom, nullptr};
    if (style) {
        // Keep the base and its resource resolution in the original dictionary.
        const auto* base = lookup.reference(*el, *style);
        if (!base || Local(*base) != "Style")
            return ResourceError(outError, "Style extraction requires a locally resolved StaticResource style");
        destination = dom.GetElement(base->parentId);
    } else if (lookup.lookup(*el, tag, true) || !lookup.error.empty()) {
        return ResourceError(outError, "Cannot safely replace an implicit or unresolved style; set a local style key first");
    }

    std::string snippet = "<Style x:Key=\"" + aero::EncodeXmlAttributeValue(key) +
                          "\" TargetType=\"" + tag + "\"";
    if (style) snippet += " BasedOn=\"" + aero::EncodeXmlAttributeValue(*style) + "\"";
    snippet += ">\n";
    Dom working = dom;
    bool hasSetters = false;
    for (const auto& attr : el->attributes) {
        const auto& name = attr.rawName;
        const auto value = TrimSv(attr.value);
        // Expressions must keep the instance's namescope and resource context.
        if (!attr.prefix.empty() || name.find('.') != std::string::npos || name == "xmlns" ||
            name == "Name" || name == "Style" || name == "Content" || name == "Text" ||
            name == "Header" || name == "Value" || name == "Command" || name == "ItemsSource" ||
            value.empty() || value.front() == '{' || aero::IsXamlEventAttributeFor(tag, name) ||
            !aero::IsXamlDirectUIPropertyFor(tag, name)) continue;
        snippet += "    <Setter Property=\"" + aero::EncodeXmlAttributeValue(name) +
                   "\" Value=\"" + aero::EncodeXmlAttributeValue(attr.value) + "\"/>\n";
        if (!working.RemoveAttributeInPlace(elemId, name, outError)) return false;
        hasSetters = true;
    }
    if (!hasSetters) return ResourceError(outError, "No local literal setters available to extract");
    snippet += "</Style>";
    if (!working.SetAttributeInPlace(elemId, "Style", "{StaticResource " + key + "}", outError)) return false;
    return FinishExtraction(dom, working, destination, snippet, outError);
}

bool XamlTemplateAndResourceService::ValidateResourceRow(const XamlResourceEntry& row, const Dom& activeDom,
    const std::filesystem::path& root, const std::filesystem::path& active,
    const std::unordered_map<std::string, std::string>& unsaved, std::string* outError) {
    if (row.sourceIdentity.empty() || row.absPath.empty() || root.empty())
        return ResourceError(outError, "Choose an indexed project resource");
    const auto file = std::filesystem::u8path(row.absPath);
    if (!InsideProject(root, file)) return ResourceError(outError, "Source is outside the active project");
    Dom diskDom;
    const Dom* doc = &activeDom;
    if (NormalizePathKey(file) != NormalizePathKey(active)) {
        const auto* buffer = XamlBuffer(file, unsaved);
        const std::string disk = buffer ? std::string{} : ReadUtf8File(file);
        if (!Dom::Parse(buffer ? *buffer : disk, diskDom, nullptr))
            return ResourceError(outError, "Resource source is missing or could not be parsed");
        doc = &diskDom;
    }
    if (doc->GetAttributeValue(row.elementId, "x:Key") != row.key ||
        XamlResourceGraphIndex::DefinitionIdentity(file, *doc, row.elementId) != row.sourceIdentity)
        return ResourceError(outError, "Resource row is stale; refresh the Resources pane and try again");
    return true;
}

bool XamlTemplateAndResourceService::ValidateScopedBrushReference(const Dom& dom, std::int32_t targetId,
    const XamlResourceEntry& resource, const std::filesystem::path& root, const std::filesystem::path& active,
    const std::unordered_map<std::string, std::string>& unsaved, const XamlResourceGraphIndex& index, std::string* outError) {
    if (!ValidateResourceRow(resource, dom, root, active, unsaved, outError)) return false;
    const auto* target = dom.GetElement(targetId);
    if (!target || !IsSimpleBrushKey(resource.key))
        return ResourceError(outError, "Only a simple explicit string-key Brush can be applied");
    if (resource.kind != "SolidColorBrush" && resource.kind != "LinearGradientBrush" && resource.kind != "RadialGradientBrush")
        return ResourceError(outError, "Only Brush definitions are supported by this action");
    for (auto* owner = target; owner; owner = dom.GetElement(owner->parentId)) {
        const auto tag = Local(*owner);
        if (!owner->prefix.empty() || tag.find('.') != std::string_view::npos ||
            tag == "ResourceDictionary" || tag == "Style" || tag == "ControlTemplate" ||
            tag == "DataTemplate" || tag == "HierarchicalDataTemplate" || tag == "ItemsPanelTemplate" ||
            dom.FindAttribute(owner->id, "xml:base"))
            return ResourceError(outError, "Template, property-element, and custom namespace targets are read-only here");
        if (const auto xmlns = dom.GetAttributeValue(owner->id, "xmlns"); xmlns &&
            *xmlns != "http://schemas.microsoft.com/winfx/2006/xaml/presentation")
            return ResourceError(outError, "Custom namespace targets are read-only here");
        if (Child(dom, *owner, "FrameworkElement.Resources"))
            return ResourceError(outError, "Use the concrete element's Resources property for scoped application");
    }
    const xaml_ops::TemplateProject resolver{root, active, unsaved, index};
    TemplateLookup lookup{dom, &resolver};
    lookup.strictBrushLookup = true;
    const auto* found = lookup.lookup(*target, resource.key);
    if (!found) {
        if (!lookup.error.empty() && lookup.error.find("not found") == std::string::npos)
            return ResourceError(outError, lookup.error);
        return ResourceError(outError, "Key is not visible from this element's Resources. App-only and unmerged definitions are browsing only");
    }
    const auto& source = lookup.source ? lookup.source->path : active;
    if (XamlResourceGraphIndex::DefinitionIdentity(source, lookup.authored(), found->id) != resource.sourceIdentity)
        return ResourceError(outError, "A different definition shadows that row here (or the dictionary was edited); choose the visible source");
    if (!found->prefix.empty()) return ResourceError(outError, "Custom Brush types are not supported");
    return true;
}

bool XamlTemplateAndResourceService::UpdateResourceValueInDom(
    aero::XamlDomDocument& dom,
    std::string_view resourceKey,
    std::string_view newValue,
    std::string* outError,
    std::int32_t exactElementId) {
    const auto key = TrimSv(resourceKey);
    const std::string value(TrimSv(newValue));
    if (key.empty() || value.empty() || value.front() == '{')
        return ResourceError(outError, "A resource key and literal color are required");
    const Node* token = exactElementId >= 0 ? dom.GetElement(exactElementId) : nullptr;
    if (exactElementId >= 0) {
        if (!token || dom.GetAttributeValue(token->id, "x:Key") != key)
            return ResourceError(outError, "The resource row no longer points to this definition");
        const auto* dict = dom.GetElement(token->parentId);
        if (!dict || (Local(*dict) != "ResourceDictionary" && Local(*dict).find(".Resources") == std::string_view::npos))
            return ResourceError(outError, "Only a dictionary definition can be edited here");
        for (auto id : dict->children) {
            if (id != exactElementId && dom.GetAttributeValue(id, "x:Key") == key)
                return ResourceError(outError, "This dictionary contains duplicate definitions with that key");
        }
    } else for (const auto& el : dom.Elements()) {
        if (dom.GetAttributeValue(el.id, "x:Key") != key) continue;
        if (token) return ResourceError(outError, "Ambiguous color key; edit the intended definition directly");
        token = &el;
    }
    if (!token) return ResourceError(outError, "Resource key not found in active XAML document");
    const auto tag = Local(*token);
    if (!token->children.empty() || (tag != "SolidColorBrush" && tag != "Color"))
        return ResourceError(outError, "The color palette only edits plain Color and SolidColorBrush literals");
    if (tag == "SolidColorBrush") {
        const auto color = TrimSv(dom.GetAttributeValue(token->id, "Color").value_or(""));
        if (color.empty() || color.front() == '{')
            return ResourceError(outError, "Edit the linked color at its definition");
        return dom.SetAttributeInPlace(token->id, "Color", value, outError);
    }
    // Patch only the literal: keep namespace, other attributes and surrounding whitespace.
    if (token->isSelfClosing) return ResourceError(outError, "Color has no text literal");
    const auto inner = std::string_view(dom.SourceText()).substr(token->openTagSpan.endOffset,
        token->closeTagSpan.startOffset - token->openTagSpan.endOffset);
    const auto literal = TrimSv(inner);
    if (literal.empty() || literal.front() == '{' || literal.find('<') != std::string_view::npos)
        return ResourceError(outError, "Expected a plain Color text literal");
    std::string source = dom.SourceText();
    source.replace(static_cast<std::size_t>(literal.data() - dom.SourceText().data()), literal.size(),
                   aero::EncodeXmlAttributeValue(value));
    Dom updated;
    if (!Dom::Parse(source, updated, outError)) return false;
    dom = std::move(updated);
    return true;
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

    // Creation helper only. Existing property-element brushes must use a span edit.
    for (const auto id : el->children) {
        const auto* child = dom.GetElement(id);
        if (child && (child->rawName == propElemTag || child->localName == localPropElemTag)) {
            if (outError) *outError = "The existing brush property cannot be replaced by this operation.";
            return false;
        }
    }
    if (const auto* attr = dom.FindAttribute(elemId, cleanProp)) {
        const auto& v = attr->value;
        const bool hex = (v.size() == 4 || v.size() == 5 || v.size() == 7 || v.size() == 9) &&
            v.front() == '#' && v.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos;
        if (attr->rawName != cleanProp || v != attr->rawValueLiteral || !hex ||
            !dom.RemoveAttributeInPlace(elemId, cleanProp, nullptr)) {
            if (outError) *outError = "Only an unset brush slot or a local hexadecimal solid value can become a gradient.";
            return false;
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
                    "\" Offset=\"" + FormatFloatClean(st.offset, 6) + "\"/>\n";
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
