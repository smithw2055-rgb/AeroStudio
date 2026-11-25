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

std::string BehaviorTreeDocument::SerializeToText() const {
    const auto g = guid.valid() ? guid : realscript::text::AssetGuid::fromCanonicalName("bt", moduleName + "." + className);
    std::string out = "@aero-graph guid=" + g.toString() +
                      " domain=\"bt\" module=\"" + moduleName + "\" class=\"" + className +
                      "\" root=\"" + rootNodeId + "\"\n\n";
    for (const auto& n : nodes) {
        const char* kStr = "Sequence";
        if (n.kind == BtNodeKind::Selector) kStr = "Selector";
        else if (n.kind == BtNodeKind::Condition) kStr = "Condition";
        else if (n.kind == BtNodeKind::Action) kStr = "Action";
        out += "bt_node id=\"" + n.id + "\" kind=\"" + kStr + "\" hook=\"" + n.hookName + "\" children=\"";
        for (std::size_t i = 0; i < n.childIds.size(); ++i) {
            if (i > 0) out.push_back(',');
            out += n.childIds[i];
        }
        out += "\"\n";
    }
    return out;
}

bool BehaviorTreeDocument::ParseFromText(std::string_view text, std::string* outError) {
    nodes.clear();
    bool sawHeader = false;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line = nl == std::string_view::npos ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = nl == std::string_view::npos ? text.size() + 1u : nl + 1u;
        line = TrimSv(line);
        if (line.empty() || line.front() == '#') continue;
        if (line.rfind("@aero-graph", 0) == 0) {
            sawHeader = true;
            const std::string m = ExtractAttr(line, "module");
            if (!m.empty()) moduleName = m;
            const std::string c = ExtractAttr(line, "class");
            if (!c.empty()) className = c;
            const std::string r = ExtractAttr(line, "root");
            if (!r.empty()) rootNodeId = r;
            continue;
        }
        if (line.rfind("bt_node ", 0) == 0) {
            BehaviorTreeNodeSpec spec{};
            spec.id = ExtractAttr(line, "id");
            const std::string k = ExtractAttr(line, "kind");
            if (k == "Selector") spec.kind = BtNodeKind::Selector;
            else if (k == "Condition") spec.kind = BtNodeKind::Condition;
            else if (k == "Action") spec.kind = BtNodeKind::Action;
            else spec.kind = BtNodeKind::Sequence;
            spec.hookName = ExtractAttr(line, "hook");
            const std::string ch = ExtractAttr(line, "children");
            if (!ch.empty()) {
                std::size_t s = 0;
                while (s <= ch.size()) {
                    const std::size_t cm = ch.find(',', s);
                    const std::string item = cm == std::string::npos ? ch.substr(s) : ch.substr(s, cm - s);
                    if (!item.empty()) spec.childIds.push_back(item);
                    if (cm == std::string::npos) break;
                    s = cm + 1u;
                }
            }
            if (!spec.id.empty()) nodes.push_back(std::move(spec));
        }
    }
    if (!sawHeader || nodes.empty()) {
        if (outError) *outError = "Invalid BehaviorTree .agraph";
        return false;
    }
    return true;
}

std::string BehaviorTreeDocument::EmitRealScriptCode() const {
    // Status codes: 0 = Failure, 1 = Success, 2 = Running
    std::string rs = "// AUTO-GENERATED BEHAVIOR TREE FROM .agraph BY AEROSTUDIO\n";
    rs += "module " + moduleName + ";\n\n";
    rs += "public class " + className + " {\n";
    rs += "    public string LastAction = \"\";\n";
    rs += "    public bool BlackboardFlag = false;\n\n";
    rs += "    public string GetLastAction() {\n";
    rs += "        return this.LastAction;\n";
    rs += "    }\n\n";
    rs += "    public int TickTree() {\n";
    rs += "        return this.Eval_" + rootNodeId + "();\n";
    rs += "    }\n\n";
    for (const auto& n : nodes) {
        rs += "    private int Eval_" + n.id + "() {\n";
        if (n.kind == BtNodeKind::Selector) {
            for (const auto& c : n.childIds) {
                rs += "        int r_" + c + " = this.Eval_" + c + "();\n";
                rs += "        if (r_" + c + " != 0) { return r_" + c + "; }\n";
            }
            rs += "        return 0;\n";
        } else if (n.kind == BtNodeKind::Sequence) {
            for (const auto& c : n.childIds) {
                rs += "        int r_" + c + " = this.Eval_" + c + "();\n";
                rs += "        if (r_" + c + " != 1) { return r_" + c + "; }\n";
            }
            rs += "        return 1;\n";
        } else if (n.kind == BtNodeKind::Condition) {
            rs += "        return this.BlackboardFlag ? 1 : 0;\n";
        } else {
            rs += "        this.LastAction = \"" + n.hookName + "\";\n";
            rs += "        return 1;\n";
        }
        rs += "    }\n\n";
    }
    rs += "}\n";
    return rs;
}

std::string ShaderGraphDocument::SerializeToText() const {
    const auto g = guid.valid() ? guid : realscript::text::AssetGuid::fromCanonicalName("shader", materialName);
    std::string out = "@aero-graph guid=" + g.toString() + " domain=\"shader\" material=\"" + materialName + "\"\n\n";
    for (const auto& n : nodes) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "shader_node id=\"%s\" op=%d val=%.4f,%.4f,%.4f,%.4f",
                      n.id.c_str(), static_cast<int>(n.op), n.values[0], n.values[1], n.values[2], n.values[3]);
        out += buf;
        if (!n.inputA.empty()) out += " inA=\"" + n.inputA + "\"";
        if (!n.inputB.empty()) out += " inB=\"" + n.inputB + "\"";
        if (!n.inputT.empty()) out += " inT=\"" + n.inputT + "\"";
        out.push_back('\n');
    }
    return out;
}

bool ShaderGraphDocument::ParseFromText(std::string_view text, std::string* outError) {
    nodes.clear();
    bool sawHdr = false;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line = nl == std::string_view::npos ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = nl == std::string_view::npos ? text.size() + 1u : nl + 1u;
        line = TrimSv(line);
        if (line.empty() || line.front() == '#') continue;
        if (line.rfind("@aero-graph", 0) == 0) {
            sawHdr = true;
            const std::string m = ExtractAttr(line, "material");
            if (!m.empty()) materialName = m;
            continue;
        }
        if (line.rfind("shader_node ", 0) == 0) {
            ShaderNodeSpec sn{};
            sn.id = ExtractAttr(line, "id");
            sn.inputA = ExtractAttr(line, "inA");
            sn.inputB = ExtractAttr(line, "inB");
            sn.inputT = ExtractAttr(line, "inT");
            const std::size_t opPos = line.find("op=");
            if (opPos != std::string_view::npos) {
                sn.op = static_cast<ShaderNodeOp>(std::atoi(std::string(line.substr(opPos + 3u, 2u)).c_str()));
            }
            const std::size_t vp = line.find("val=");
            if (vp != std::string_view::npos) {
                std::string_view rest = line.substr(vp + 4u);
                const std::size_t sp = rest.find(' ');
                if (sp != std::string_view::npos) rest = rest.substr(0, sp);
                int idx = 0;
                std::size_t cs = 0;
                while (cs <= rest.size() && idx < 4) {
                    const std::size_t cm = rest.find(',', cs);
                    const std::string part = std::string(cm == std::string::npos ? rest.substr(cs) : rest.substr(cs, cm - cs));
                    sn.values[idx++] = static_cast<float>(std::atof(part.c_str()));
                    if (cm == std::string::npos) break;
                    cs = cm + 1u;
                }
            }
            if (!sn.id.empty()) nodes.push_back(std::move(sn));
        }
    }
    if (!sawHdr || nodes.empty()) {
        if (outError) *outError = "Invalid ShaderGraph .agraph";
        return false;
    }
    return true;
}

std::string ShaderGraphDocument::EmitGlslFragmentShader() const {
    std::string glsl =
        "#version 330 core\n"
        "// AUTO-GENERATED PBR SHADER FROM .agraph (" + materialName + ")\n"
        "in vec2 vUv;\n"
        "in vec3 vWorldNormal;\n"
        "in vec3 vViewDir;\n"
        "uniform float uTime;\n"
        "uniform vec3 uSunDir;\n"
        "out vec4 FragColor;\n\n"
        "void main() {\n";

    std::string albedoVar = "vec3(0.8, 0.8, 0.8)";
    std::string roughVar = "vec3(0.5)";
    for (const auto& n : nodes) {
        char line[256];
        switch (n.op) {
            case ShaderNodeOp::UvCoord:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = vec3(vUv, 0.0);\n", n.id.c_str());
                glsl += line;
                break;
            case ShaderNodeOp::TimeScalar:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = vec3(uTime);\n", n.id.c_str());
                glsl += line;
                break;
            case ShaderNodeOp::ColorConst:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = vec3(%.4f, %.4f, %.4f);\n",
                              n.id.c_str(), n.values[0], n.values[1], n.values[2]);
                glsl += line;
                break;
            case ShaderNodeOp::FloatConst:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = vec3(%.4f);\n", n.id.c_str(), n.values[0]);
                glsl += line;
                break;
            case ShaderNodeOp::Multiply:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = n_%s * n_%s;\n",
                              n.id.c_str(), n.inputA.c_str(), n.inputB.c_str());
                glsl += line;
                break;
            case ShaderNodeOp::Add:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = n_%s + n_%s;\n",
                              n.id.c_str(), n.inputA.c_str(), n.inputB.c_str());
                glsl += line;
                break;
            case ShaderNodeOp::Lerp:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = mix(n_%s, n_%s, clamp(n_%s.x, 0.0, 1.0));\n",
                              n.id.c_str(), n.inputA.c_str(), n.inputB.c_str(), n.inputT.c_str());
                glsl += line;
                break;
            case ShaderNodeOp::Fresnel:
                std::snprintf(line, sizeof(line),
                              "    vec3 n_%s = vec3(pow(1.0 - max(dot(normalize(vWorldNormal), normalize(vViewDir)), 0.0), %.4f));\n",
                              n.id.c_str(), n.values[0] > 0.0f ? n.values[0] : 4.0f);
                glsl += line;
                break;
            case ShaderNodeOp::PbrMaster:
                if (!n.inputA.empty()) albedoVar = "n_" + n.inputA;
                if (!n.inputB.empty()) roughVar = "n_" + n.inputB;
                break;
        }
    }

    glsl += "    vec3 N = normalize(vWorldNormal);\n";
    glsl += "    float ndl = max(dot(N, normalize(-uSunDir)), 0.15);\n";
    glsl += "    vec3 lit = (" + albedoVar + ") * ndl * (1.15 - 0.25 * (" + roughVar + ").x);\n";
    glsl += "    FragColor = vec4(lit, 1.0);\n";
    glsl += "}\n";
    return glsl;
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
