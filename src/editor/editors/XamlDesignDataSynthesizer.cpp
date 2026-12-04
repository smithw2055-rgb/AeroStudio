#include "aero_studio/editors/XamlDesignDataSynthesizer.hpp"
#include "aero/compiler/XamlSchemaDef.hpp"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <unordered_set>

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
        if (std::tolower(static_cast<unsigned char>(str[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool EqualsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    return a.size() == b.size() && StartsWithIgnoreCase(a, b);
}

[[nodiscard]] std::string StripTypeNamespaceSv(std::string_view raw) {
    raw = TrimSv(raw);
    if (const std::size_t colons = raw.rfind("::"); colons != std::string_view::npos) {
        raw = raw.substr(colons + 2u);
    }
    if (const std::size_t dot = raw.rfind('.'); dot != std::string_view::npos) {
        raw = raw.substr(dot + 1u);
    }
    return std::string(TrimSv(raw));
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

[[nodiscard]] std::string EscapeJsonString(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 4u);
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

struct ParsedBindingClause {
    bool valid = false;
    std::string path;
    std::string elementName;
    std::string fallbackValue;
    std::string stringFormat;
    std::string converter;
    std::string converterParam;
    bool hasFallback = false;
};

[[nodiscard]] ParsedBindingClause TryParseBindingExpression(std::string_view rawVal) {
    ParsedBindingClause res;
    std::string_view t = TrimSv(rawVal);
    if (t.size() < 8u || t.front() != '{' || t.back() != '}') return res;
    t = TrimSv(t.substr(1u, t.size() - 2u));
    if (!StartsWithIgnoreCase(t, "Binding")) return res;
    if (t.size() > 7u && !std::isspace(static_cast<unsigned char>(t[7]))) return res;

    res.valid = true;
    std::string_view body = TrimSv(t.substr(7u));
    if (body.empty()) {
        res.path = ".";
        return res;
    }

    // Split top-level commas (respecting single/double quotes and nested `{...}`)
    std::vector<std::string_view> clauses;
    int braceDepth = 0;
    char quote = '\0';
    std::size_t segStart = 0u;
    for (std::size_t i = 0u; i < body.size(); ++i) {
        const char c = body[i];
        if (quote != '\0') {
            if (c == quote) quote = '\0';
        } else if (c == '\'' || c == '"') {
            quote = c;
        } else if (c == '{') {
            ++braceDepth;
        } else if (c == '}') {
            if (braceDepth > 0) --braceDepth;
        } else if (c == ',' && braceDepth == 0) {
            clauses.push_back(TrimSv(body.substr(segStart, i - segStart)));
            segStart = i + 1u;
        }
    }
    clauses.push_back(TrimSv(body.substr(segStart)));

    auto unquoteSv = [](std::string_view sv) -> std::string {
        sv = TrimSv(sv);
        if (sv.size() >= 2u &&
            ((sv.front() == '\'' && sv.back() == '\'') || (sv.front() == '"' && sv.back() == '"'))) {
            sv = sv.substr(1u, sv.size() - 2u);
        }
        return std::string(sv);
    };

    for (std::size_t i = 0u; i < clauses.size(); ++i) {
        const std::string_view cl = clauses[i];
        if (cl.empty()) continue;

        // Find top-level '='
        std::size_t eqPos = std::string_view::npos;
        int bd = 0;
        char q = '\0';
        for (std::size_t k = 0u; k < cl.size(); ++k) {
            const char c = cl[k];
            if (q != '\0') {
                if (c == q) q = '\0';
            } else if (c == '\'' || c == '"') {
                q = c;
            } else if (c == '{') {
                ++bd;
            } else if (c == '}') {
                if (bd > 0) --bd;
            } else if (c == '=' && bd == 0) {
                eqPos = k;
                break;
            }
        }

        if (eqPos == std::string_view::npos) {
            if (i == 0u) {
                res.path = unquoteSv(cl);
            }
            continue;
        }

        const std::string_view key = TrimSv(cl.substr(0u, eqPos));
        std::string val = unquoteSv(cl.substr(eqPos + 1u));
        if (EqualsIgnoreCase(key, "Path")) {
            res.path = std::move(val);
        } else if (EqualsIgnoreCase(key, "ElementName")) {
            res.elementName = std::move(val);
        } else if (EqualsIgnoreCase(key, "FallbackValue")) {
            res.hasFallback = true;
            res.fallbackValue = std::move(val);
        } else if (EqualsIgnoreCase(key, "StringFormat")) {
            if (val.size() >= 2u && val[0] == '{' && val[1] == '}') {
                val.erase(0u, 2u);
            }
            res.stringFormat = std::move(val);
        } else if (EqualsIgnoreCase(key, "Converter")) {
            res.converter = std::move(val);
        } else if (EqualsIgnoreCase(key, "ConverterParameter")) {
            res.converterParam = std::move(val);
        }
    }
    return res;
}

[[nodiscard]] std::string ApplySimpleStringFormat(std::string_view fmt, std::string_view rawVal) {
    if (fmt.empty()) return std::string(rawVal);
    // Replace `{0}` or `{0:...}` (including F0/F1/F2/D2/D3/P0/N0 numeric specifiers) with formatted `rawVal`
    const std::size_t openB = fmt.find("{0");
    if (openB != std::string_view::npos) {
        const std::size_t closeB = fmt.find('}', openB + 2u);
        if (closeB != std::string_view::npos) {
            std::string formatted(rawVal);
            if (openB + 2u < closeB && fmt[openB + 2u] == ':') {
                const std::string_view spec = TrimSv(fmt.substr(openB + 3u, closeB - openB - 3u));
                if (!spec.empty()) {
                    const std::string numStr(TrimSv(rawVal));
                    char* endPtr = nullptr;
                    const double dv = std::strtod(numStr.c_str(), &endPtr);
                    if (!numStr.empty() && endPtr == numStr.c_str() + numStr.size() && std::isfinite(dv)) {
                        const char code = static_cast<char>(std::toupper(static_cast<unsigned char>(spec.front())));
                        int prec = -1;
                        if (spec.size() > 1u) {
                            prec = std::atoi(std::string(spec.substr(1u)).c_str());
                        }
                        char buf[64]{};
                        if (code == 'F') {
                            const int dec = std::clamp(prec >= 0 ? prec : 2, 0, 6);
                            std::snprintf(buf, sizeof(buf), "%.*f", dec, dv);
                            formatted = buf;
                        } else if (code == 'D') {
                            const int width = std::clamp(prec >= 1 ? prec : 1, 1, 16);
                            const long long iv = std::llround(dv);
                            std::snprintf(buf, sizeof(buf), "%0*lld", width, iv);
                            formatted = buf;
                        } else if (code == 'P') {
                            const int dec = std::clamp(prec >= 0 ? prec : 0, 0, 4);
                            const double pct = (std::fabs(dv) <= 1.0001) ? (dv * 100.0) : dv;
                            std::snprintf(buf, sizeof(buf), "%.*f%%", dec, pct);
                            formatted = buf;
                        } else if (code == 'N') {
                            const int dec = std::clamp(prec >= 0 ? prec : 0, 0, 4);
                            std::snprintf(buf, sizeof(buf), "%.*f", dec, dv);
                            std::string s(buf);
                            const std::size_t dotPos = s.find('.');
                            const std::size_t intEnd = (dotPos != std::string::npos) ? dotPos : s.size();
                            const std::size_t intStart = (!s.empty() && s.front() == '-') ? 1u : 0u;
                            std::string grouped;
                            grouped.append(s.substr(0u, intStart));
                            for (std::size_t k = intStart; k < intEnd; ++k) {
                                if (k > intStart && ((intEnd - k) % 3u) == 0u) {
                                    grouped.push_back(',');
                                }
                                grouped.push_back(s[k]);
                            }
                            if (dotPos != std::string::npos) {
                                grouped.append(s.substr(dotPos));
                            }
                            formatted = std::move(grouped);
                        }
                    }
                }
            }
            std::string out(fmt.substr(0u, openB));
            out.append(formatted);
            out.append(fmt.substr(closeB + 1u));
            return out;
        }
    }
    return std::string(rawVal);
}

[[nodiscard]] std::string CoerceSampleForTargetAttr(
    std::string_view attrLocalName,
    std::string_view converterExpr,
    std::string val) {
    if (attrLocalName == "Visibility") {
        const std::string_view trimmed = TrimSv(val);
        bool boolVal = false;
        bool isBoolLiteral = false;
        if (EqualsIgnoreCase(trimmed, "true") || trimmed == "1") {
            boolVal = true;
            isBoolLiteral = true;
        } else if (EqualsIgnoreCase(trimmed, "false") || trimmed == "0") {
            boolVal = false;
            isBoolLiteral = true;
        }
        if (isBoolLiteral) {
            std::string lowConv(converterExpr);
            for (char& ch : lowConv) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            const bool invert = (lowConv.find("inverse") != std::string::npos) ||
                                (lowConv.find("invert") != std::string::npos) ||
                                (lowConv.find("notbool") != std::string::npos);
            if (invert) boolVal = !boolVal;
            return boolVal ? "Visible" : "Collapsed";
        }
    }
    return val;
}

// Lightweight recursive JSON object reader flattening `"a": { "b": 1 }` -> `{"a.b": "1", "b": "1"}`
class MiniJsonScanner {
public:
    explicit MiniJsonScanner(std::string_view src) noexcept : src_(src) {}

    void ParseRoot(std::unordered_map<std::string, std::string>& outMap) {
        SkipWs();
        if (pos_ < src_.size() && src_[pos_] == '{') {
            ParseObject({}, outMap);
        }
    }

private:
    void SkipWs() noexcept {
        while (pos_ < src_.size() && std::isspace(static_cast<unsigned char>(src_[pos_]))) {
            ++pos_;
        }
    }

    std::string ParseString() {
        if (pos_ >= src_.size() || src_[pos_] != '"') return {};
        ++pos_;
        std::string out;
        while (pos_ < src_.size()) {
            const char c = src_[pos_++];
            if (c == '"') break;
            if (c == '\\' && pos_ < src_.size()) {
                const char esc = src_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    default: out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return out;
    }

    void SkipArray(std::string& outSummary) {
        if (pos_ >= src_.size() || src_[pos_] != '[') return;
        ++pos_;
        int depth = 1;
        int count = 0;
        SkipWs();
        if (pos_ < src_.size() && src_[pos_] != ']') count = 1;
        while (pos_ < src_.size() && depth > 0) {
            const char c = src_[pos_++];
            if (c == '"') {
                --pos_;
                (void)ParseString();
            } else if (c == '[') {
                ++depth;
            } else if (c == ']') {
                --depth;
            } else if (c == ',' && depth == 1) {
                ++count;
            }
        }
        outSummary = "[" + std::to_string(count) + " items]";
    }

    void ParseObject(const std::string& prefix, std::unordered_map<std::string, std::string>& outMap) {
        if (pos_ >= src_.size() || src_[pos_] != '{') return;
        ++pos_;
        for (;;) {
            SkipWs();
            if (pos_ >= src_.size()) break;
            if (src_[pos_] == '}') {
                ++pos_;
                break;
            }
            if (src_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (src_[pos_] != '"') {
                ++pos_;
                continue;
            }
            const std::string key = ParseString();
            SkipWs();
            if (pos_ < src_.size() && src_[pos_] == ':') ++pos_;
            SkipWs();
            if (pos_ >= src_.size()) break;

            const std::string fullKey = prefix.empty() ? key : (prefix + "." + key);
            const char vCh = src_[pos_];
            if (vCh == '{') {
                ParseObject(fullKey, outMap);
            } else if (vCh == '[') {
                std::string arrSummary;
                SkipArray(arrSummary);
                outMap[fullKey] = arrSummary;
            } else if (vCh == '"') {
                const std::string sVal = ParseString();
                outMap[fullKey] = sVal;
                if (!prefix.empty() && outMap.count(key) == 0u) outMap[key] = sVal;
            } else {
                const std::size_t start = pos_;
                while (pos_ < src_.size() && src_[pos_] != ',' && src_[pos_] != '}' &&
                       !std::isspace(static_cast<unsigned char>(src_[pos_]))) {
                    ++pos_;
                }
                std::string lit(src_.substr(start, pos_ - start));
                if (lit == "true") lit = "True";
                else if (lit == "false") lit = "False";
                else if (lit == "null") lit.clear();
                outMap[fullKey] = lit;
                if (!prefix.empty() && outMap.count(key) == 0u) outMap[key] = lit;
            }
        }
    }

    std::string_view src_;
    std::size_t pos_ = 0u;
};

[[nodiscard]] std::string ToPascalCaseFromPrivateField(std::string_view fieldName) {
    if (fieldName.empty()) return {};
    if (fieldName.front() == '_') fieldName.remove_prefix(1);
    if (fieldName.empty()) return {};
    std::string out(fieldName);
    out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

} // namespace

// ============================================================================
// 1. MVVM ViewModel & RelayCommand Discovery + Binding Formatter
// ============================================================================

std::vector<XamlBindingCandidate> XamlDesignDataSynthesizer::DiscoverViewModelBindings(
    const std::vector<XamlScriptSourceRef>& scripts) {
    std::vector<XamlBindingCandidate> results;

    for (const auto& sc : scripts) {
        if (sc.content.empty()) continue;

        std::string currentClass;
        bool isRelevantClass = false;
        bool pendingObservableAttr = false;
        bool pendingObservablePropAttr = false;
        bool pendingRelayCommandAttr = false;
        int braceDepth = 0;
        int classBraceDepth = -1;

        std::istringstream iss(sc.content);
        std::string rawLine;
        int lineNo = 0;

        while (std::getline(iss, rawLine)) {
            ++lineNo;
            std::string_view t = TrimSv(rawLine);
            if (const std::size_t cmt = t.find("//"); cmt != std::string_view::npos) {
                t = TrimSv(t.substr(0u, cmt));
            }
            if (t.empty()) continue;

            if (t.front() == '[') {
                if (t.find("ObservableProperty") != std::string_view::npos) {
                    pendingObservablePropAttr = true;
                } else if (t.find("RelayCommand") != std::string_view::npos) {
                    pendingRelayCommandAttr = true;
                } else if (t.find("Observable") != std::string_view::npos ||
                           t.find("ViewModel") != std::string_view::npos ||
                           t.find("Bindable") != std::string_view::npos) {
                    pendingObservableAttr = true;
                }
            }

            if (currentClass.empty()) {
                if (const std::size_t clsPos = t.find("class ");
                    clsPos != std::string_view::npos &&
                    (StartsWithIgnoreCase(t, "public ") || StartsWithIgnoreCase(t, "internal "))) {
                    std::string_view rest = TrimSv(t.substr(clsPos + 6u));
                    std::size_t nEnd = 0u;
                    while (nEnd < rest.size() &&
                           (std::isalnum(static_cast<unsigned char>(rest[nEnd])) || rest[nEnd] == '_')) {
                        ++nEnd;
                    }
                    if (nEnd > 0u) {
                        currentClass.assign(rest.substr(0u, nEnd));
                        std::string baseType;
                        if (const std::size_t colon = rest.find(':', nEnd); colon != std::string_view::npos) {
                            std::string_view bp = TrimSv(rest.substr(colon + 1u));
                            std::size_t bEnd = 0u;
                            while (bEnd < bp.size() && bp[bEnd] != '{' && bp[bEnd] != ',') ++bEnd;
                            baseType = StripTypeNamespaceSv(bp.substr(0u, bEnd));
                        }
                        isRelevantClass =
                            pendingObservableAttr ||
                            currentClass.find("ViewModel") != std::string::npos ||
                            currentClass.find("Model") != std::string::npos ||
                            currentClass.find("State") != std::string::npos ||
                            baseType == "ObservableObject" ||
                            baseType == "ViewModelBase" ||
                            baseType == "INotifyPropertyChanged" ||
                            baseType == "Window" ||
                            baseType == "UserControl" ||
                            baseType == "Page";
                        pendingObservableAttr = false;
                        classBraceDepth = braceDepth + 1;
                    }
                }
            } else if (isRelevantClass && braceDepth == classBraceDepth) {
                // Handle `[ObservableProperty] private float _health;`
                if (pendingObservablePropAttr && StartsWithIgnoreCase(t, "private ")) {
                    std::string_view rest = TrimSv(t.substr(8u));
                    const std::size_t sp = rest.find(' ');
                    if (sp != std::string_view::npos) {
                        const std::string typeTok = StripTypeNamespaceSv(rest.substr(0u, sp));
                        std::string_view np = TrimSv(rest.substr(sp + 1u));
                        std::size_t ne = 0u;
                        while (ne < np.size() && (std::isalnum(static_cast<unsigned char>(np[ne])) || np[ne] == '_')) ++ne;
                        const std::string propName = ToPascalCaseFromPrivateField(np.substr(0u, ne));
                        if (!propName.empty()) {
                            results.push_back(XamlBindingCandidate{
                                currentClass, propName, "Property", typeTok, sc.filePath, lineNo});
                        }
                    }
                    pendingObservablePropAttr = false;
                } else if (pendingRelayCommandAttr && StartsWithIgnoreCase(t, "public ")) {
                    // `[RelayCommand] public void Boost()` -> `BoostCommand`
                    std::string_view rest = TrimSv(t.substr(7u));
                    const std::size_t paren = rest.find('(');
                    if (paren != std::string_view::npos) {
                        std::size_t nameEnd = paren;
                        while (nameEnd > 0u && std::isspace(static_cast<unsigned char>(rest[nameEnd - 1u]))) --nameEnd;
                        std::size_t nameStart = nameEnd;
                        while (nameStart > 0u &&
                               (std::isalnum(static_cast<unsigned char>(rest[nameStart - 1u])) || rest[nameStart - 1u] == '_')) {
                            --nameStart;
                        }
                        if (nameEnd > nameStart) {
                            std::string mName(rest.substr(nameStart, nameEnd - nameStart));
                            if (mName.find("Command") == std::string::npos) mName += "Command";
                            results.push_back(XamlBindingCandidate{
                                currentClass, mName, "Command", "RelayCommand", sc.filePath, lineNo});
                        }
                    }
                    pendingRelayCommandAttr = false;
                } else if (StartsWithIgnoreCase(t, "public ") &&
                           !StartsWithIgnoreCase(t, "public static ") &&
                           !StartsWithIgnoreCase(t, "public const ") &&
                           !StartsWithIgnoreCase(t, "public event ") &&
                           !StartsWithIgnoreCase(t, "public override ") &&
                           !StartsWithIgnoreCase(t, "public virtual ") &&
                           t.find('(') == std::string_view::npos) {
                    std::string_view rest = TrimSv(t.substr(7u));
                    if (StartsWithIgnoreCase(rest, "readonly ")) {
                        rest = TrimSv(rest.substr(9u));
                    }
                    const std::size_t sp = rest.find(' ');
                    if (sp != std::string_view::npos) {
                        const std::string typeTok = StripTypeNamespaceSv(rest.substr(0u, sp));
                        std::string_view np = TrimSv(rest.substr(sp + 1u));
                        std::size_t ne = 0u;
                        while (ne < np.size() && (std::isalnum(static_cast<unsigned char>(np[ne])) || np[ne] == '_')) ++ne;
                        if (ne > 0u && typeTok != "class" && typeTok != "enum" && typeTok != "struct" && typeTok != "delegate") {
                            const std::string memberName(np.substr(0u, ne));
                            if (memberName != currentClass && !memberName.empty() && memberName.front() != '_') {
                                const bool isCmd =
                                    typeTok == "RelayCommand" || typeTok == "ICommand" ||
                                    typeTok == "DelegateCommand" || typeTok == "RoutedCommand";
                                results.push_back(XamlBindingCandidate{
                                    currentClass,
                                    memberName,
                                    isCmd ? "Command" : "Property",
                                    typeTok,
                                    sc.filePath,
                                    lineNo});
                            }
                        }
                    }
                }
            }

            for (char ch : t) {
                if (ch == '{') {
                    ++braceDepth;
                } else if (ch == '}') {
                    --braceDepth;
                    if (!currentClass.empty() && braceDepth < classBraceDepth) {
                        currentClass.clear();
                        isRelevantClass = false;
                        classBraceDepth = -1;
                    }
                }
            }
        }
    }

    return results;
}

std::vector<XamlBindingCandidate> XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
    const std::filesystem::path& projectRoot,
    const std::unordered_map<std::string, std::string>& unsavedBuffers) {
    std::vector<XamlScriptSourceRef> scripts;
    std::unordered_set<std::string> seenPaths;

    std::error_code ec;
    if (!projectRoot.empty() && std::filesystem::exists(projectRoot, ec)) {
        for (auto it = std::filesystem::recursive_directory_iterator(
                 projectRoot, std::filesystem::directory_options::skip_permission_denied, ec);
             !ec && it != std::filesystem::recursive_directory_iterator();
             it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const auto extU8 = it->path().extension().generic_u8string();
            const std::string ext(reinterpret_cast<const char*>(extU8.data()), extU8.size());
            if (ext != ".rs" && ext != ".rscript") continue;
            const auto genU8 = it->path().generic_u8string();
            const std::string genPath(reinterpret_cast<const char*>(genU8.data()), genU8.size());
            seenPaths.insert(genPath);
            if (const auto bit = unsavedBuffers.find(genPath); bit != unsavedBuffers.end()) {
                scripts.push_back(XamlScriptSourceRef{genPath, bit->second});
            } else {
                scripts.push_back(XamlScriptSourceRef{genPath, ReadUtf8File(it->path())});
            }
        }
    }

    for (const auto& [path, buf] : unsavedBuffers) {
        if (seenPaths.count(path) == 0u) {
            scripts.push_back(XamlScriptSourceRef{path, buf});
        }
    }

    return DiscoverViewModelBindings(scripts);
}

std::string XamlDesignDataSynthesizer::FormatBindingMarkup(
    std::string_view path,
    std::string_view mode,
    std::string_view fallbackVal,
    std::string_view stringFormat,
    std::string_view elementName) {
    return FormatBindingMarkupEx(path, mode, fallbackVal, stringFormat, elementName, {}, {}, {}, {});
}

std::string XamlDesignDataSynthesizer::FormatBindingMarkupEx(
    std::string_view path,
    std::string_view mode,
    std::string_view fallbackVal,
    std::string_view stringFormat,
    std::string_view elementName,
    std::string_view relativeSource,
    std::string_view converter,
    std::string_view converterParam,
    std::string_view updateSourceTrigger) {
    const std::string_view cleanPath = TrimSv(path);
    const std::string_view cleanMode = TrimSv(mode);
    const std::string_view cleanFallback = TrimSv(fallbackVal);
    const std::string_view cleanFormat = TrimSv(stringFormat);
    const std::string_view cleanElem = TrimSv(elementName);
    const std::string_view cleanRel = TrimSv(relativeSource);
    const std::string_view cleanConv = TrimSv(converter);
    const std::string_view cleanConvParam = TrimSv(converterParam);
    const std::string_view cleanTrigger = TrimSv(updateSourceTrigger);

    std::string out = "{Binding";
    bool hasClause = false;
    auto appendClause = [&](const std::string& clause) {
        if (hasClause) out += ", ";
        else out.push_back(' ');
        out += clause;
        hasClause = true;
    };

    if (!cleanPath.empty() && cleanPath != ".") {
        appendClause(std::string(cleanPath));
    }
    if (!cleanElem.empty()) {
        appendClause("ElementName=" + std::string(cleanElem));
    } else if (!cleanRel.empty() && !EqualsIgnoreCase(cleanRel, "None")) {
        if (cleanRel.front() == '{') {
            appendClause("RelativeSource=" + std::string(cleanRel));
        } else {
            appendClause("RelativeSource={RelativeSource " + std::string(cleanRel) + "}");
        }
    }
    if (!cleanMode.empty() && !EqualsIgnoreCase(cleanMode, "Default")) {
        appendClause("Mode=" + std::string(cleanMode));
    }
    if (!cleanTrigger.empty() && !EqualsIgnoreCase(cleanTrigger, "Default")) {
        appendClause("UpdateSourceTrigger=" + std::string(cleanTrigger));
    }
    if (!cleanConv.empty()) {
        if (cleanConv.front() == '{') {
            appendClause("Converter=" + std::string(cleanConv));
        } else {
            appendClause("Converter={StaticResource " + std::string(cleanConv) + "}");
        }
    }
    if (!cleanConvParam.empty()) {
        if (cleanConvParam.find(',') != std::string_view::npos || cleanConvParam.find(' ') != std::string_view::npos) {
            appendClause("ConverterParameter='" + std::string(cleanConvParam) + "'");
        } else {
            appendClause("ConverterParameter=" + std::string(cleanConvParam));
        }
    }
    if (!cleanFallback.empty()) {
        if (cleanFallback.find(',') != std::string_view::npos || cleanFallback.find(' ') != std::string_view::npos) {
            appendClause("FallbackValue='" + std::string(cleanFallback) + "'");
        } else {
            appendClause("FallbackValue=" + std::string(cleanFallback));
        }
    }
    if (!cleanFormat.empty()) {
        std::string fmt(cleanFormat);
        if (!fmt.empty() && fmt.front() == '{' && !(fmt.size() >= 2u && fmt[1] == '}')) {
            fmt.insert(0u, "{}");
        }
        appendClause("StringFormat='" + fmt + "'");
    }
    out.push_back('}');
    return out;
}

// ============================================================================
// 2. Design-Time `d:*` Attributes & Sample Data JSON Synthesis / Preview XAML
// ============================================================================

XamlDesignTimeMetrics XamlDesignDataSynthesizer::ReadDesignMetrics(const aero::XamlDomDocument& dom) {
    XamlDesignTimeMetrics m{};
    const std::int32_t rootId = dom.RootElementId();
    const auto* rootEl = dom.GetElement(rootId);
    if (!rootEl) return m;

    for (const auto& attr : rootEl->attributes) {
        if (attr.rawName == "d:DesignWidth" || (attr.prefix == "d" && attr.localName == "DesignWidth")) {
            const float w = static_cast<float>(std::atof(attr.value.c_str()));
            if (w > 0.0f) {
                m.hasDesignWidth = true;
                m.designWidth = w;
            }
        } else if (attr.rawName == "d:DesignHeight" || (attr.prefix == "d" && attr.localName == "DesignHeight")) {
            const float h = static_cast<float>(std::atof(attr.value.c_str()));
            if (h > 0.0f) {
                m.hasDesignHeight = true;
                m.designHeight = h;
            }
        } else if (attr.rawName == "d:DataContext" || (attr.prefix == "d" && attr.localName == "DataContext")) {
            m.designDataContext = attr.value;
        }
    }
    return m;
}

std::filesystem::path XamlDesignDataSynthesizer::ResolveSampleDataJsonPath(
    const std::filesystem::path& projectRoot,
    std::string_view docStem) {
    const std::string stem = TrimSv(docStem).empty() ? "SampleData" : std::string(TrimSv(docStem));
    const std::string fileUtf8 = stem + ".json";
    const std::filesystem::path filePath = std::filesystem::u8path(fileUtf8.begin(), fileUtf8.end());
    if (projectRoot.empty()) {
        return std::filesystem::path(".aerocache") / "sample_data" / filePath;
    }

    std::error_code ec;
    const auto uiSamplePath = projectRoot / "ui" / "SampleData" / filePath;
    if (std::filesystem::exists(uiSamplePath, ec)) {
        return uiSamplePath;
    }
    const auto cacheSamplePath = projectRoot / ".aerocache" / "sample_data" / filePath;
    return cacheSamplePath;
}

std::string XamlDesignDataSynthesizer::LoadSampleDataJson(
    const std::filesystem::path& projectRoot,
    std::string_view docStem,
    std::string* outDatasetName,
    int* outFieldCount) {
    const auto path = ResolveSampleDataJsonPath(projectRoot, docStem);
    if (outDatasetName) {
        const auto u8 = path.filename().generic_u8string();
        *outDatasetName = std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
    }
    const std::string json = ReadUtf8File(path);
    if (outFieldCount) {
        *outFieldCount = CountSampleJsonFields(json);
    }
    return json;
}

bool XamlDesignDataSynthesizer::SaveSampleDataJson(
    const std::filesystem::path& projectRoot,
    std::string_view docStem,
    std::string_view jsonText,
    std::filesystem::path* outSavedPath,
    std::string* outError) {
    if (projectRoot.empty()) {
        if (outError) *outError = "No active project root directory";
        return false;
    }
    const std::string stem = TrimSv(docStem).empty() ? "SampleData" : std::string(TrimSv(docStem));
    const std::string fileUtf8 = stem + ".json";
    const std::filesystem::path filePath = std::filesystem::u8path(fileUtf8.begin(), fileUtf8.end());
    std::error_code ec;
    const auto uiSamplePath = projectRoot / "ui" / "SampleData" / filePath;
    const std::filesystem::path targetPath = std::filesystem::exists(uiSamplePath, ec)
        ? uiSamplePath
        : (projectRoot / ".aerocache" / "sample_data" / filePath);

    std::filesystem::create_directories(targetPath.parent_path(), ec);
    std::ofstream ofs(targetPath, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        if (outError) {
            const auto u8 = targetPath.generic_u8string();
            *outError = "Failed to open '" + std::string(reinterpret_cast<const char*>(u8.data()), u8.size()) + "' for writing";
        }
        return false;
    }
    ofs.write(jsonText.data(), static_cast<std::streamsize>(jsonText.size()));
    if (!ofs.good()) {
        if (outError) *outError = "Failed writing sample data JSON";
        return false;
    }
    if (outSavedPath) *outSavedPath = targetPath;
    return true;
}

std::string XamlDesignDataSynthesizer::NormalizeDesignDataPresetName(std::string_view presetName) {
    std::string low(TrimSv(presetName));
    for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (low.empty() || low == "default") return "Default";
    if (low == "empty" || low == "none" || low == "null") return "Empty";
    if (low == "legendary" || low == "overdrive" || low == "max") return "Legendary";
    if (low == "localizationlong" || low == "localization long-text" || low == "localization_long_text" ||
        low == "longtext" || low == "loc") {
        return "LocalizationLong";
    }
    return std::string(TrimSv(presetName));
}

std::string XamlDesignDataSynthesizer::BuildPresetSampleJson(
    const aero::XamlDomDocument& dom,
    const std::vector<XamlBindingCandidate>& vmCandidates,
    std::string_view presetName,
    std::string_view baseSampleJson,
    const std::filesystem::path& projectRoot,
    bool* outInvalidDiskJson) {
    if (outInvalidDiskJson) *outInvalidDiskJson = false;
    const std::string normPreset = NormalizeDesignDataPresetName(presetName);

    auto isValidJsonObject = [](std::string_view raw) -> bool {
        if (TrimSv(raw).empty()) return false;
        std::string parseErr;
        const auto parsed = realscript::tooling::Json::parse(std::string(raw), parseErr);
        return parsed.has_value() && parsed->isObject();
    };

    // 1. Check project sampledata/<Preset>.json or ui/SampleData/<Preset>.json on disk
    if (!projectRoot.empty()) {
        std::error_code ec;
        const std::filesystem::path candidates[] = {
            projectRoot / "sampledata" / (normPreset + ".json"),
            projectRoot / "ui" / "SampleData" / (normPreset + ".json"),
        };
        for (const auto& p : candidates) {
            if (std::filesystem::exists(p, ec) && std::filesystem::is_regular_file(p, ec)) {
                const std::string diskJson = ReadUtf8File(p);
                if (!TrimSv(diskJson).empty()) {
                    if (isValidJsonObject(diskJson)) {
                        return diskJson;
                    }
                    if (outInvalidDiskJson) *outInvalidDiskJson = true;
                }
            }
        }
    }

    if (normPreset == "Default") {
        if (isValidJsonObject(baseSampleJson)) {
            return std::string(baseSampleJson);
        }
        return GenerateDefaultSampleJson(dom, vmCandidates);
    }

    struct PresetField {
        std::string key;
        std::string rawJsonLiteral;
    };
    std::vector<PresetField> fields;
    std::unordered_set<std::string> emittedKeys;
    std::unordered_map<std::string, std::string> vmTypesByMember;
    for (const auto& c : vmCandidates) {
        if (c.memberKind == "Property") {
            vmTypesByMember[c.memberName] = c.valueTypeName;
        }
    }

    auto emitField = [&](const std::string& path, std::string_view targetTag, std::string_view targetProp) {
        if (path.empty() || path == "." || emittedKeys.count(path) > 0u) return;
        emittedKeys.insert(path);
        std::string vType;
        if (const auto it = vmTypesByMember.find(path); it != vmTypesByMember.end()) {
            vType = it->second;
        }
        const bool isBool = (vType == "bool" || aero::IsXamlBoolPropertyFor(targetTag, targetProp));
        const bool isInt = (vType == "int" || vType == "long" || aero::IsXamlIntPropertyFor(targetTag, targetProp));
        const bool isFloat = (vType == "float" || vType == "double" || aero::IsXamlFloatPropertyFor(targetTag, targetProp) ||
                              targetProp == "Value" || path.find("Energy") != std::string::npos ||
                              path.find("Health") != std::string::npos || path.find("Shield") != std::string::npos);
        const bool isBrush = (aero::IsXamlBrushPropertyFor(targetTag, targetProp) || path.find("Color") != std::string::npos);

        std::string val;
        if (normPreset == "Empty") {
            if (isBool) val = "false";
            else if (isInt) val = "0";
            else if (isFloat) val = "0.0";
            else if (isBrush) val = "\"#FF334155\"";
            else if (targetProp == "Visibility") val = "\"Collapsed\"";
            else val = "\"\"";
        } else if (normPreset == "Legendary") {
            if (isBool) val = "true";
            else if (isInt) val = "9999";
            else if (isFloat) val = (targetProp == "Opacity") ? "1.0" : "100.0";
            else if (isBrush) val = "\"#FFF59E0B\"";
            else if (targetProp == "Visibility") val = "\"Visible\"";
            else if (path.find("Score") != std::string::npos || path.find("Label") != std::string::npos) {
                val = "\"Energy: 100 / 100 [MAX]\"";
            } else {
                val = "\"OVERDRIVE: LEGENDARY BEACON\"";
            }
        } else if (normPreset == "LocalizationLong") {
            if (isBool) val = "true";
            else if (isInt) val = "88";
            else if (isFloat) val = (targetProp == "Opacity") ? "1.0" : "88.0";
            else if (isBrush) val = "\"#FF38BDF8\"";
            else if (targetProp == "Visibility") val = "\"Visible\"";
            else {
                val = "\"MAINWORLD TELEMETRY \\u2014 EXTENDED LOCALIZATION DIAGNOSTIC HEADER STRING FOR OVERFLOW CHECK (" +
                      EscapeJsonString(path) + ")\"";
            }
        } else {
            val = "\"[" + EscapeJsonString(normPreset) + "] " + EscapeJsonString(path) + "\"";
        }
        fields.push_back(PresetField{path, std::move(val)});
    };

    for (const auto& el : dom.Elements()) {
        const std::string tag = el.localName.empty() ? el.rawName : el.localName;
        const auto xName = dom.GetAttributeValue(el.id, "x:Name");
        for (const auto& attr : el.attributes) {
            const auto parsed = TryParseBindingExpression(attr.value);
            if (parsed.valid && parsed.elementName.empty()) {
                emitField(parsed.path, tag, attr.localName);
            } else if (xName && !xName->empty() &&
                       (attr.localName == "Text" || attr.localName == "Content" || attr.localName == "Value")) {
                emitField(std::string(*xName), tag, attr.localName);
            }
        }
    }
    for (const auto& cand : vmCandidates) {
        if (cand.memberKind == "Property") {
            emitField(cand.memberName, {}, {});
        }
    }
    // Always seed canonical HUD keys so unbound/default layouts react visibly
    emitField("TitleText", "TextBlock", "Text");
    emitField("ScoreLabel", "TextBlock", "Text");
    emitField("EnergyBar", "ProgressBar", "Value");
    emitField("EnergyValue", "ProgressBar", "Value");
    emitField("StatusTitle", "TextBlock", "Text");

    std::string json = "{\n";
    for (std::size_t i = 0u; i < fields.size(); ++i) {
        json += "  \"" + EscapeJsonString(fields[i].key) + "\": " + fields[i].rawJsonLiteral;
        if (i + 1u < fields.size()) json.push_back(',');
        json.push_back('\n');
    }
    json += "}\n";
    return json;
}

std::string XamlDesignDataSynthesizer::GenerateDefaultSampleJson(
    const aero::XamlDomDocument& dom,
    const std::vector<XamlBindingCandidate>& vmCandidates) {
    struct MockField {
        std::string key;
        std::string rawJsonLiteral;
    };
    std::vector<MockField> fields;
    std::unordered_set<std::string> emittedKeys;

    std::unordered_map<std::string, std::string> vmTypesByMember;
    for (const auto& c : vmCandidates) {
        if (c.memberKind == "Property") {
            vmTypesByMember[c.memberName] = c.valueTypeName;
        }
    }

    auto addField = [&](const std::string& path, std::string_view targetTag, std::string_view targetProp) {
        if (path.empty() || path == "." || emittedKeys.count(path) > 0u) return;
        emittedKeys.insert(path);

        std::string vType;
        if (const auto it = vmTypesByMember.find(path); it != vmTypesByMember.end()) {
            vType = it->second;
        }

        std::string jsonVal;
        if (vType == "bool" || aero::IsXamlBoolPropertyFor(targetTag, targetProp)) {
            jsonVal = "true";
        } else if (vType == "int" || vType == "long" || aero::IsXamlIntPropertyFor(targetTag, targetProp)) {
            jsonVal = "42";
        } else if (vType == "float" || vType == "double" || aero::IsXamlFloatPropertyFor(targetTag, targetProp)) {
            if (targetProp == "Opacity") jsonVal = "1.0";
            else if (targetProp == "Value" || path.find("Health") != std::string::npos || path.find("Energy") != std::string::npos) {
                jsonVal = "75";
            } else {
                jsonVal = "64.0";
            }
        } else if (aero::IsXamlBrushPropertyFor(targetTag, targetProp) || path.find("Color") != std::string::npos) {
            jsonVal = "\"#FF38BDF8\"";
        } else if (targetProp == "Visibility") {
            jsonVal = "\"Visible\"";
        } else {
            jsonVal = "\"" + EscapeJsonString("Sample " + path) + "\"";
        }
        fields.push_back(MockField{path, std::move(jsonVal)});
    };

    // 1. Discover `{Binding ...}` paths directly from the XAML DOM
    for (const auto& el : dom.Elements()) {
        const std::string tag = el.localName.empty() ? el.rawName : el.localName;
        for (const auto& attr : el.attributes) {
            const auto parsed = TryParseBindingExpression(attr.value);
            if (parsed.valid && parsed.elementName.empty()) {
                addField(parsed.path, tag, attr.localName);
            }
        }
    }

    // 2. Supplement with reflected ViewModel properties if not already present
    for (const auto& cand : vmCandidates) {
        if (cand.memberKind == "Property") {
            addField(cand.memberName, {}, {});
        }
    }

    // 3. Always include helpful starter HUD sample tokens if document had zero bindings yet
    if (fields.empty()) {
        fields.push_back({"TitleText", "\"AERO HUD PREVIEW\""});
        fields.push_back({"ScoreLabel", "\"Boost Count: 24\""});
        fields.push_back({"Energy", "78"});
        fields.push_back({"StatusText", "\"Design-Time Sample Data Active\""});
    }

    std::string json = "{\n";
    for (std::size_t i = 0u; i < fields.size(); ++i) {
        json += "  \"" + EscapeJsonString(fields[i].key) + "\": " + fields[i].rawJsonLiteral;
        if (i + 1u < fields.size()) json.push_back(',');
        json.push_back('\n');
    }
    json += "}\n";
    return json;
}

std::unordered_map<std::string, std::string> XamlDesignDataSynthesizer::ParseSampleJsonValues(
    std::string_view sampleJsonText) {
    std::unordered_map<std::string, std::string> map;
    if (TrimSv(sampleJsonText).empty()) return map;
    MiniJsonScanner scanner(sampleJsonText);
    scanner.ParseRoot(map);
    return map;
}

std::string XamlDesignDataSynthesizer::MergeOverridesIntoSampleJson(
    std::string_view baseSampleJson,
    const std::unordered_map<std::string, std::string>& overrides) {
    if (overrides.empty()) {
        return std::string(baseSampleJson);
    }

    auto formatJsonValueLiteral = [](std::string_view raw) -> std::string {
        const std::string_view t = TrimSv(raw);
        if (EqualsIgnoreCase(t, "true")) return "true";
        if (EqualsIgnoreCase(t, "false")) return "false";
        if (!t.empty() && t.front() != '#' && t.front() != '+') {
            const bool leadingZeroOctal =
                (t.size() > 1u && t[0] == '0' && t[1] != '.') ||
                (t.size() > 2u && t[0] == '-' && t[1] == '0' && t[2] != '.');
            if (!leadingZeroOctal) {
                const std::string s(t);
                char* endPtr = nullptr;
                const double dv = std::strtod(s.c_str(), &endPtr);
                if (endPtr == s.c_str() + s.size() && std::isfinite(dv)) {
                    return s;
                }
            }
        }
        return "\"" + EscapeJsonString(raw) + "\"";
    };

    std::vector<std::pair<std::string, std::string>> ordered;
    std::unordered_map<std::string, std::size_t> keyToIndex;

    std::string parseErr;
    if (const auto parsed = realscript::tooling::Json::parse(std::string(baseSampleJson), parseErr);
        parsed.has_value() && parsed->isObject()) {
        for (const auto& [k, v] : parsed->objectValue()) {
            keyToIndex[k] = ordered.size();
            ordered.emplace_back(k, v.dump());
        }
    } else {
        const auto flat = ParseSampleJsonValues(baseSampleJson);
        for (const auto& [k, v] : flat) {
            if (k.find('.') != std::string::npos) continue;
            keyToIndex[k] = ordered.size();
            ordered.emplace_back(k, formatJsonValueLiteral(v));
        }
    }

    std::vector<std::string> sortedOverrideKeys;
    sortedOverrideKeys.reserve(overrides.size());
    for (const auto& [k, _] : overrides) {
        if (!TrimSv(k).empty()) sortedOverrideKeys.push_back(k);
    }
    std::sort(sortedOverrideKeys.begin(), sortedOverrideKeys.end());
    for (const auto& k : sortedOverrideKeys) {
        const std::string jsonLit = formatJsonValueLiteral(overrides.at(k));
        if (const auto it = keyToIndex.find(k); it != keyToIndex.end()) {
            ordered[it->second].second = jsonLit;
        } else {
            keyToIndex[k] = ordered.size();
            ordered.emplace_back(k, jsonLit);
        }
    }

    std::string out = "{\n";
    for (std::size_t i = 0u; i < ordered.size(); ++i) {
        out += "  \"" + EscapeJsonString(ordered[i].first) + "\": " + ordered[i].second;
        if (i + 1u < ordered.size()) out.push_back(',');
        out.push_back('\n');
    }
    out += "}\n";
    return out;
}

int XamlDesignDataSynthesizer::CountSampleJsonFields(std::string_view sampleJsonText) {
    return static_cast<int>(ParseSampleJsonValues(sampleJsonText).size());
}

std::string XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(
    std::string_view rawXaml,
    std::string_view sampleJsonText,
    bool enableSampleData) {
    aero::XamlDomDocument previewDom;
    if (!aero::XamlDomDocument::Parse(rawXaml, previewDom, nullptr) || previewDom.RootElementId() < 0) {
        return std::string(rawXaml);
    }

    const auto sampleMap = enableSampleData
        ? ParseSampleJsonValues(sampleJsonText)
        : std::unordered_map<std::string, std::string>{};

    // Apply root `d:DesignWidth` / `d:DesignHeight` to preview root so responsive Artboard resize renders 1:1
    const std::int32_t rootId = previewDom.RootElementId();
    if (rootId >= 0) {
        const auto metrics = ReadDesignMetrics(previewDom);
        if (metrics.hasDesignWidth) {
            char b[32]{};
            std::snprintf(b, sizeof(b), "%.0f", static_cast<double>(metrics.designWidth));
            (void)previewDom.SetAttributeInPlace(rootId, "Width", b, nullptr);
        }
        if (metrics.hasDesignHeight) {
            char b[32]{};
            std::snprintf(b, sizeof(b), "%.0f", static_cast<double>(metrics.designHeight));
            (void)previewDom.SetAttributeInPlace(rootId, "Height", b, nullptr);
        }
    }

    // Collect design-time attribute overrides (`d:IsHidden` always applies at design time!) & binding resolutions
    const std::size_t elemCount = previewDom.ElementCount();
    for (std::size_t idx = 0u; idx < elemCount; ++idx) {
        const auto elemId = static_cast<std::int32_t>(idx);
        const auto* el = previewDom.GetElement(elemId);
        if (!el) continue;

        std::vector<std::pair<std::string, std::string>> attrOverrides;
        std::vector<std::string> dAttrsToStrip;
        bool designHidden = false;

        for (const auto& attr : el->attributes) {
            if (attr.prefix == "d" || attr.rawName.rfind("d:", 0) == 0) {
                dAttrsToStrip.push_back(attr.rawName);
                const std::string_view dLocal = attr.localName.empty()
                    ? std::string_view(attr.rawName).substr(2u)
                    : std::string_view(attr.localName);
                if (dLocal == "IsHidden" && EqualsIgnoreCase(TrimSv(attr.value), "true")) {
                    designHidden = true;
                } else if (enableSampleData &&
                    (dLocal == "Text" || dLocal == "Value" || dLocal == "Content" ||
                     dLocal == "Visibility" || dLocal == "Background" ||
                     dLocal == "Foreground" || dLocal == "Opacity" ||
                     dLocal == "Width" || dLocal == "Height" || dLocal == "IsChecked")) {
                    attrOverrides.emplace_back(std::string(dLocal), attr.value);
                }
                continue;
            }
            if ((attr.prefix == "mc" && attr.localName == "Ignorable") ||
                attr.rawName == "xmlns:d" || attr.rawName == "xmlns:mc") {
                dAttrsToStrip.push_back(attr.rawName);
                continue;
            }

            if (enableSampleData) {
                const auto bind = TryParseBindingExpression(attr.value);
                const std::string_view targetLocal = attr.localName.empty()
                    ? std::string_view(attr.rawName)
                    : std::string_view(attr.localName);
                if (bind.valid && bind.elementName.empty() && !bind.path.empty()) {
                    if (const auto it = sampleMap.find(bind.path); it != sampleMap.end()) {
                        attrOverrides.emplace_back(
                            attr.rawName,
                            CoerceSampleForTargetAttr(
                                targetLocal,
                                bind.converter,
                                ApplySimpleStringFormat(bind.stringFormat, it->second)));
                    } else if (bind.hasFallback) {
                        attrOverrides.emplace_back(
                            attr.rawName,
                            CoerceSampleForTargetAttr(
                                targetLocal,
                                bind.converter,
                                ApplySimpleStringFormat(bind.stringFormat, bind.fallbackValue)));
                    }
                } else if (bind.valid && !bind.elementName.empty()) {
                    const std::string elemPropPath = bind.path.empty() || bind.path == "."
                        ? std::string("Value")
                        : bind.path;
                    std::optional<std::string> resolvedElemVal;
                    const std::string compoundSampleKey = bind.elementName + "." + elemPropPath;
                    if (const auto csIt = sampleMap.find(compoundSampleKey); csIt != sampleMap.end()) {
                        resolvedElemVal = csIt->second;
                    } else if ((elemPropPath == "Value" || elemPropPath == "Text" || elemPropPath == "Content") &&
                               sampleMap.count(bind.elementName) > 0u) {
                        resolvedElemVal = sampleMap.at(bind.elementName);
                    } else {
                        const std::int32_t srcId = previewDom.FindElementByName(bind.elementName);
                        if (srcId >= 0) {
                            if (const auto sv = previewDom.GetAttributeValue(srcId, elemPropPath)) {
                                const auto nestedBind = TryParseBindingExpression(*sv);
                                if (nestedBind.valid && nestedBind.elementName.empty() && !nestedBind.path.empty()) {
                                    if (const auto nsIt = sampleMap.find(nestedBind.path); nsIt != sampleMap.end()) {
                                        resolvedElemVal = nsIt->second;
                                    } else if (nestedBind.hasFallback) {
                                        resolvedElemVal = nestedBind.fallbackValue;
                                    }
                                } else {
                                    resolvedElemVal = std::string(*sv);
                                }
                            } else if (elemPropPath == "ActualWidth") {
                                if (const auto wv = previewDom.GetAttributeValue(srcId, "Width")) {
                                    resolvedElemVal = std::string(*wv);
                                }
                            } else if (elemPropPath == "ActualHeight") {
                                if (const auto hv = previewDom.GetAttributeValue(srcId, "Height")) {
                                    resolvedElemVal = std::string(*hv);
                                }
                            }
                        }
                    }
                    if (!resolvedElemVal.has_value() && bind.hasFallback) {
                        resolvedElemVal = bind.fallbackValue;
                    }
                    if (resolvedElemVal.has_value()) {
                        attrOverrides.emplace_back(
                            attr.rawName,
                            CoerceSampleForTargetAttr(
                                targetLocal,
                                bind.converter,
                                ApplySimpleStringFormat(bind.stringFormat, *resolvedElemVal)));
                    }
                } else if (enableSampleData && elemId != rootId) {
                    // Also allow sampleJson keyed by `<x:Name>` or `<x:Name>.<Prop>` (handy for unbound controls like HudWorkbench!)
                    if (const auto xName = previewDom.GetAttributeValue(elemId, "x:Name"); xName && !xName->empty()) {
                        const std::string compoundKey = std::string(*xName) + "." + attr.localName;
                        if (const auto cit = sampleMap.find(compoundKey); cit != sampleMap.end()) {
                            attrOverrides.emplace_back(attr.rawName, cit->second);
                        } else if ((attr.localName == "Text" || attr.localName == "Content" || attr.localName == "Value") &&
                                   sampleMap.count(std::string(*xName)) > 0u) {
                            attrOverrides.emplace_back(attr.rawName, sampleMap.at(std::string(*xName)));
                        }
                    }
                }
            }
        }

        for (const auto& dName : dAttrsToStrip) {
            (void)previewDom.RemoveAttributeInPlace(elemId, dName, nullptr);
        }
        for (const auto& [propName, resolvedVal] : attrOverrides) {
            (void)previewDom.SetAttributeInPlace(elemId, propName, resolvedVal, nullptr);
        }
        if (designHidden) {
            bool alreadyCollapsed = false;
            if (const auto vis = previewDom.GetAttributeValue(elemId, "Visibility")) {
                alreadyCollapsed = EqualsIgnoreCase(TrimSv(*vis), "Collapsed");
            }
            if (!alreadyCollapsed) {
                (void)previewDom.SetAttributeInPlace(elemId, "Visibility", "Hidden", nullptr);
            }
        }
    }

    return previewDom.SourceText();
}

// ============================================================================
// 3. RealScript Event Handler Generation, Discovery & Line Lookup
// ============================================================================

std::vector<XamlCodeBehindMethod> XamlDesignDataSynthesizer::DiscoverCodeBehindMethods(
    std::string_view rsCode) {
    std::vector<XamlCodeBehindMethod> out;
    if (rsCode.empty()) return out;

    std::vector<XamlCodeBehindMethod> eventSigMatches;
    std::vector<XamlCodeBehindMethod> otherPublicMethods;
    std::unordered_set<std::string> seen;
    std::istringstream iss{std::string(rsCode)};
    std::string line;
    int ln = 0;
    while (std::getline(iss, line)) {
        ++ln;
        std::string_view t = TrimSv(line);
        if (t.empty() || StartsWithIgnoreCase(t, "//") || StartsWithIgnoreCase(t, "/*") || StartsWithIgnoreCase(t, "*")) {
            continue;
        }
        const std::size_t voidPos = line.find("void ");
        if (voidPos == std::string::npos) continue;
        if (voidPos > 0u) {
            const char prev = line[voidPos - 1u];
            if (std::isalnum(static_cast<unsigned char>(prev)) || prev == '_') continue;
        }
        std::string_view prefix = TrimSv(std::string_view(line).substr(0u, voidPos));
        const bool isPrivate = prefix.find("private") != std::string_view::npos;
        std::size_t nameStart = voidPos + 5u;
        while (nameStart < line.size() && std::isspace(static_cast<unsigned char>(line[nameStart]))) ++nameStart;
        std::size_t nameEnd = nameStart;
        while (nameEnd < line.size() &&
               (std::isalnum(static_cast<unsigned char>(line[nameEnd])) || line[nameEnd] == '_')) {
            ++nameEnd;
        }
        if (nameEnd <= nameStart) continue;
        std::string methodName = line.substr(nameStart, nameEnd - nameStart);
        if (methodName == "InitializeComponent" || methodName == "Dispose" ||
            methodName == "DisposeSubtree" || methodName == "OnApplyTemplate" ||
            methodName == "Main") {
            continue;
        }
        std::size_t openParen = nameEnd;
        while (openParen < line.size() && std::isspace(static_cast<unsigned char>(line[openParen]))) ++openParen;
        if (openParen >= line.size() || line[openParen] != '(') continue;
        const std::size_t closeParen = line.find(')', openParen + 1u);
        std::string params = (closeParen != std::string::npos)
            ? std::string(TrimSv(std::string_view(line).substr(openParen + 1u, closeParen - openParen - 1u)))
            : std::string{};
        const bool looksLikeEventSig = (params.find("EventArgs") != std::string::npos) ||
                                       (params.find("object ") != std::string::npos && params.find(',') != std::string::npos);
        if (isPrivate && !looksLikeEventSig) continue;
        if (params.size() > 36u) {
            params = params.substr(0u, 33u) + "...";
        }
        if (seen.insert(methodName).second) {
            XamlCodeBehindMethod m;
            m.methodName = std::move(methodName);
            m.signature = "(" + params + ")";
            m.line1Based = ln;
            if (looksLikeEventSig) {
                eventSigMatches.push_back(std::move(m));
            } else {
                otherPublicMethods.push_back(std::move(m));
            }
        }
    }
    out.reserve(eventSigMatches.size() + otherPublicMethods.size());
    for (auto& m : eventSigMatches) out.push_back(std::move(m));
    for (auto& m : otherPublicMethods) out.push_back(std::move(m));
    return out;
}

int XamlDesignDataSynthesizer::FindEventHandlerLineInScript(
    std::string_view rsCode,
    std::string_view handlerName) {
    handlerName = TrimSv(handlerName);
    if (rsCode.empty() || handlerName.empty()) return 0;

    const std::string voidNeedle = "void " + std::string(handlerName);
    std::istringstream iss{std::string(rsCode)};
    std::string line;
    int ln = 0;
    while (std::getline(iss, line)) {
        ++ln;
        std::string_view t = TrimSv(line);
        if (StartsWithIgnoreCase(t, "//")) continue;
        const std::size_t p = line.find(voidNeedle);
        if (p != std::string::npos) {
            std::size_t after = p + voidNeedle.size();
            while (after < line.size() && std::isspace(static_cast<unsigned char>(line[after]))) ++after;
            if (after < line.size() && line[after] == '(') {
                return ln;
            }
        }
    }
    return 0;
}

XamlEventHandlerResult XamlDesignDataSynthesizer::EnsureEventHandlerInScript(
    std::string_view rsCode,
    std::string_view eventName,
    std::string_view handlerName) {
    (void)eventName;
    XamlEventHandlerResult out;
    out.handlerName = std::string(TrimSv(handlerName));
    if (out.handlerName.empty()) {
        out.handlerName = "On" + std::string(TrimSv(eventName).empty() ? "Event" : TrimSv(eventName));
    }

    const int existingLine = FindEventHandlerLineInScript(rsCode, out.handlerName);
    if (existingLine > 0) {
        out.updatedCode.assign(rsCode);
        out.line1Based = existingLine;
        out.inserted = false;
        return out;
    }

    const std::string nl = (rsCode.find("\r\n") != std::string_view::npos) ? "\r\n" : "\n";

    // Find the closing `}` of the first top-level `class` in `rsCode`
    std::size_t classKw = rsCode.find("class ");
    std::size_t classCloseBracePos = std::string_view::npos;
    if (classKw != std::string_view::npos) {
        const std::size_t openBrace = rsCode.find('{', classKw);
        if (openBrace != std::string_view::npos) {
            int depth = 0;
            bool inStr = false;
            bool inLineCmt = false;
            for (std::size_t i = openBrace; i < rsCode.size(); ++i) {
                const char c = rsCode[i];
                if (inLineCmt) {
                    if (c == '\n') inLineCmt = false;
                    continue;
                }
                if (inStr) {
                    if (c == '\\' && i + 1u < rsCode.size()) {
                        ++i;
                        continue;
                    }
                    if (c == '"') inStr = false;
                    continue;
                }
                if (c == '/' && i + 1u < rsCode.size() && rsCode[i + 1u] == '/') {
                    inLineCmt = true;
                    ++i;
                    continue;
                }
                if (c == '"') {
                    inStr = true;
                    continue;
                }
                if (c == '{') {
                    ++depth;
                } else if (c == '}') {
                    --depth;
                    if (depth == 0) {
                        classCloseBracePos = i;
                        break;
                    }
                }
            }
        }
    }

    const std::string methodStub =
        nl + "    public void " + out.handlerName + "(object sender, RoutedEventArgs e) {" +
        nl + "    }" + nl;

    if (classCloseBracePos == std::string_view::npos) {
        // Fallback: synthesize a minimal RealScript class containing the handler
        std::string code(rsCode);
        if (TrimSv(code).empty()) {
            code = "module AeroSample;" + nl + nl +
                   "import Aero.UI;" + nl + nl +
                   "public partial class ViewLogic {" +
                   methodStub + "}" + nl;
        } else {
            code += nl + "public partial class ViewLogic {" + methodStub + "}" + nl;
        }
        out.updatedCode = std::move(code);
        out.line1Based = std::max(1, FindEventHandlerLineInScript(out.updatedCode, out.handlerName));
        out.inserted = true;
        return out;
    }

    // Rewind to beginning of the closing `}` line so indentation stays clean
    std::size_t insertPos = classCloseBracePos;
    while (insertPos > 0u && (rsCode[insertPos - 1u] == ' ' || rsCode[insertPos - 1u] == '\t')) {
        --insertPos;
    }

    std::string updated;
    updated.reserve(rsCode.size() + methodStub.size() + 8u);
    updated.append(rsCode.substr(0u, insertPos));
    if (!updated.empty() && updated.back() != '\n') {
        updated += nl;
    }
    updated += "    public void " + out.handlerName + "(object sender, RoutedEventArgs e) {" + nl +
               "    }" + nl;
    updated.append(rsCode.substr(insertPos));

    out.updatedCode = std::move(updated);
    out.line1Based = std::max(1, FindEventHandlerLineInScript(out.updatedCode, out.handlerName));
    out.inserted = true;
    return out;
}

} // namespace aero_studio
