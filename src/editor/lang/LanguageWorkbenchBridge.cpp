#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>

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

[[nodiscard]] std::string ExtractAttr(std::string_view line, std::string_view key) {
    const std::string pat = std::string(key) + "=\"";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return {};
    const std::size_t start = p + pat.size();
    const std::size_t end = line.find('"', start);
    if (end == std::string_view::npos) return {};
    return std::string(line.substr(start, end - start));
}

[[nodiscard]] std::string ToLanguageServiceDocPath(std::string_view rawPath) {
    if (rawPath.size() >= 3u && rawPath.substr(rawPath.size() - 3u) == ".rs") {
        return std::string(rawPath.substr(0, rawPath.size() - 3u)) + ".rscript";
    }
    return std::string(rawPath);
}

} // namespace

std::string StateGraphDocument::SerializeToText() const {
    const auto effectiveGuid = guid.valid()
        ? guid
        : realscript::text::AssetGuid::fromCanonicalName("agraph", moduleName + "." + className);
    std::string out = "@aero-graph guid=" + effectiveGuid.toString() +
                      " version=1 module=\"" + moduleName + "\" class=\"" + className + "\"\n\n";
    for (const auto& s : states) {
        char coords[64];
        std::snprintf(coords, sizeof(coords), "%.1f,%.1f", s.x, s.y);
        out += "state id=\"" + s.id + "\" title=\"" + (s.title.empty() ? s.id : s.title) +
               "\" pos=" + coords +
               " initial=" + (s.isInitial ? "true" : "false");
        if (!s.onEnterHook.empty()) out += " on_enter=\"" + s.onEnterHook + "\"";
        if (!s.onTickHook.empty()) out += " on_tick=\"" + s.onTickHook + "\"";
        out.push_back('\n');
    }
    if (!transitions.empty()) out.push_back('\n');
    for (const auto& tr : transitions) {
        out += "transition from=\"" + tr.fromStateId + "\" to=\"" + tr.toStateId +
               "\" trigger=\"" + tr.triggerName + "\"\n";
    }
    return out;
}

bool StateGraphDocument::ParseFromText(std::string_view text, std::string* outError) {
    states.clear();
    transitions.clear();
    bool sawHeader = false;

    std::size_t pos = 0;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line = nl == std::string_view::npos
            ? text.substr(pos)
            : text.substr(pos, nl - pos);
        pos = nl == std::string_view::npos ? text.size() + 1u : nl + 1u;
        line = TrimSv(line);
        if (line.empty() || line.front() == '#') continue;

        if (line.rfind("@aero-graph", 0) == 0) {
            sawHeader = true;
            const std::size_t gp = line.find("guid=");
            if (gp != std::string_view::npos && gp + 41u <= line.size()) {
                if (auto g = realscript::text::AssetGuid::parse(line.substr(gp + 5u, 36u))) {
                    guid = *g;
                }
            }
            const std::string mod = ExtractAttr(line, "module");
            if (!mod.empty()) moduleName = mod;
            const std::string cls = ExtractAttr(line, "class");
            if (!cls.empty()) className = cls;
            continue;
        }

        if (line.rfind("state ", 0) == 0) {
            StateNodeSpec s{};
            s.id = ExtractAttr(line, "id");
            s.title = ExtractAttr(line, "title");
            if (s.title.empty()) s.title = s.id;
            s.onEnterHook = ExtractAttr(line, "on_enter");
            s.onTickHook = ExtractAttr(line, "on_tick");
            s.isInitial = (line.find("initial=true") != std::string_view::npos);
            const std::size_t pp = line.find("pos=");
            if (pp != std::string_view::npos) {
                std::string_view rest = line.substr(pp + 4u);
                const std::size_t sp = rest.find(' ');
                if (sp != std::string_view::npos) rest = rest.substr(0, sp);
                const std::size_t comma = rest.find(',');
                if (comma != std::string_view::npos) {
                    char b1[32]{}, b2[32]{};
                    std::memcpy(b1, rest.data(), std::min<std::size_t>(comma, 31u));
                    std::memcpy(b2, rest.data() + comma + 1u, std::min<std::size_t>(rest.size() - comma - 1u, 31u));
                    s.x = static_cast<float>(std::atof(b1));
                    s.y = static_cast<float>(std::atof(b2));
                }
            }
            if (!s.id.empty()) states.push_back(std::move(s));
        } else if (line.rfind("transition ", 0) == 0) {
            StateTransitionSpec t{};
            t.fromStateId = ExtractAttr(line, "from");
            t.toStateId = ExtractAttr(line, "to");
            t.triggerName = ExtractAttr(line, "trigger");
            if (!t.fromStateId.empty() && !t.toStateId.empty()) {
                transitions.push_back(std::move(t));
            }
        }
    }

    if (!sawHeader || states.empty()) {
        if (outError) *outError = "Invalid or empty .agraph state machine document";
        return false;
    }
    return true;
}

std::string StateGraphDocument::EmitRealScriptCode() const {
    std::string initialState = states.empty() ? "Idle" : states.front().id;
    for (const auto& s : states) {
        if (s.isInitial) {
            initialState = s.id;
            break;
        }
    }

    std::string rs;
    rs.reserve(1024u);
    rs += "// AUTO-GENERATED FROM .agraph BY AEROSTUDIO — DO NOT EDIT MANUALLY\n";
    rs += "module " + moduleName + ";\n\n";
    rs += "public class " + className + " {\n";
    rs += "    public string CurrentState = \"" + initialState + "\";\n";
    rs += "    public int TransitionCount = 0;\n";
    rs += "    public int TickCount = 0;\n\n";
    rs += "    public string GetState() {\n";
    rs += "        return this.CurrentState;\n";
    rs += "    }\n\n";
    rs += "    public bool FireTrigger(string triggerName) {\n";
    for (const auto& tr : transitions) {
        rs += "        if (this.CurrentState == \"" + tr.fromStateId + "\" && triggerName == \"" + tr.triggerName + "\") {\n";
        rs += "            this.CurrentState = \"" + tr.toStateId + "\";\n";
        rs += "            this.TransitionCount = this.TransitionCount + 1;\n";
        rs += "            return true;\n";
        rs += "        }\n";
    }
    rs += "        return false;\n";
    rs += "    }\n\n";
    rs += "    public void Update(double dt) {\n";
    rs += "        this.TickCount = this.TickCount + 1;\n";
    rs += "    }\n";
    rs += "}\n";
    return rs;
}

XamlSplitDesignerSession::XamlSplitDesignerSession(EditorTransactionBus& transactionBus)
    : transactionBus_(transactionBus) {}

bool XamlSplitDesignerSession::LoadSource(std::string xamlText, std::string* outError) {
    selectedElementId_ = -1;
    return aero::XamlDomDocument::Parse(xamlText, dom_, outError);
}

void XamlSplitDesignerSession::ApplyTextWithoutHistory(const std::string& nextText) {
    (void)aero::XamlDomDocument::Parse(nextText, dom_, nullptr);
}

std::int32_t XamlSplitDesignerSession::SyncSelectionFromCodeCursor(
    std::int32_t line1Based,
    std::int32_t col1Based) noexcept {
    selectedElementId_ = dom_.FindElementAtLineCol(line1Based, col1Based);
    return selectedElementId_;
}

bool XamlSplitDesignerSession::SetAttributeFromDesigner(
    std::int32_t elementId,
    std::string_view attrName,
    std::string_view newValue,
    std::string mergeKey) {
    const std::string beforeText = dom_.SourceText();
    aero::XamlDomDocument working = dom_;
    if (!working.SetAttributeInPlace(elementId, attrName, newValue, nullptr)) {
        return false;
    }
    const std::string afterText = working.SourceText();
    return transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
        "Set XAML " + std::string(attrName),
        beforeText,
        afterText,
        [this](const std::string& txt) { ApplyTextWithoutHistory(txt); },
        std::move(mergeKey)));
}

bool XamlSplitDesignerSession::InsertChildControlFromPalette(
    std::int32_t parentElementId,
    std::string_view childTagSnippet) {
    const std::string beforeText = dom_.SourceText();
    aero::XamlDomDocument working = dom_;
    if (!working.InsertChildInPlace(parentElementId, childTagSnippet, 4u, nullptr)) {
        return false;
    }
    const std::string afterText = working.SourceText();
    return transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
        "Insert XAML Control",
        beforeText,
        afterText,
        [this](const std::string& txt) { ApplyTextWithoutHistory(txt); }));
}

LanguageWorkbenchBridge::LanguageWorkbenchBridge() {
    realscript::compiler::CompilationOptions opts{};
    opts.allowDefaultBuiltinPacks = true;
    service_.setCompilationOptions(opts);
}

void LanguageWorkbenchBridge::InjectEngineAmbientStubs(const realscript::game::GameApi& api) {
    auto stubs = api.generatedSources();
    service_.setAmbientSources(std::move(stubs));
}

std::vector<realscript::tooling::LanguageDiagnostic> LanguageWorkbenchBridge::OpenOrUpdateDocument(
    const std::string& virtualOrAbsPath,
    const std::string& content) {
    const std::string lsPath = ToLanguageServiceDocPath(virtualOrAbsPath);
    if (!service_.isOpenDocument(lsPath)) {
        service_.open(lsPath, content, nextVersion_++);
    } else {
        service_.update(lsPath, content, nextVersion_++);
    }
    auto diags = service_.diagnostics(lsPath);
    for (auto& d : diags) {
        d.location.path = virtualOrAbsPath;
    }
    return diags;
}

std::vector<realscript::tooling::CompletionItem> LanguageWorkbenchBridge::CompleteAt(
    const std::string& path,
    std::size_t line0Based,
    std::size_t col0Based) {
    return service_.completion(ToLanguageServiceDocPath(path), realscript::text::LinePosition{line0Based, col0Based});
}

std::optional<realscript::tooling::HoverInfo> LanguageWorkbenchBridge::HoverAt(
    const std::string& path,
    std::size_t line0Based,
    std::size_t col0Based) {
    return service_.hover(ToLanguageServiceDocPath(path), realscript::text::LinePosition{line0Based, col0Based});
}

std::string LanguageWorkbenchBridge::FormatDocumentText(const std::string& path) {
    const std::string lsPath = ToLanguageServiceDocPath(path);
    const std::string original = service_.documentContent(lsPath);
    const auto edits = service_.formatDocument(lsPath, 4u);
    if (edits.empty()) return original;
    if (edits.size() == 1u) {
        return edits.front().replacement;
    }
    return original;
}

} // namespace aero_studio
