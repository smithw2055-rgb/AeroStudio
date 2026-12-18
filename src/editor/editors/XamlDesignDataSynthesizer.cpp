#include "aero_studio/editors/XamlDesignDataSynthesizer.hpp"
#include "XamlIsolatedItemPreview.hpp"
#include "XamlNameScope.hpp"
#include "aero_studio/editors/XamlTemplateAndResourceService.hpp"
#include "aero/compiler/XamlSchemaDef.hpp"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <unordered_set>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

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
    bool hasExplicitSource = false;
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
        } else if (EqualsIgnoreCase(key, "Source") || EqualsIgnoreCase(key, "RelativeSource")) {
            res.hasExplicitSource = true;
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

using SampleJson = realscript::tooling::Json;
std::string_view SkipSampleJsonBom(std::string_view bytes) {
    if (bytes.substr(0, 3) == "\xef\xbb\xbf") bytes.remove_prefix(3);
    return bytes;
}
using SampleMap = std::unordered_map<std::string, std::string>;

// The inspector needs scalar summaries, not individual list rows. Keep array
// references into the parsed JSON until the preview has consumed the rows.
struct SampleFields {
    SampleMap values;
    std::unordered_map<std::string, const SampleJson::Array*> collections;

    void Read(const SampleJson& json, const std::string& path = {}) {
        if (json.isObject()) {
            for (const auto& [key, value] : json.objectValue()) {
                const auto full = path.empty() ? key : path + "." + key;
                Read(value, full);
                if (!path.empty() && !value.isObject() && !value.isArray()) {
                    values.try_emplace(key, values.at(full)); // legacy short-name lookup
                }
            }
        } else if (json.isArray()) {
            collections[path] = &json.arrayValue();
            values[path] = "[" + std::to_string(json.arrayValue().size()) + " items]";
        } else {
            // A primitive item is the data context itself: Text="{Binding}".
            auto& text = values[path.empty() ? "." : path];
            if (json.isString()) text = json.stringValue();
            else if (json.isBool()) text = json.boolValue() ? "True" : "False";
            else if (json.isNumber()) {
                // Json::dump uses 17 digits; display 0.1, not 0.10000000000000001.
                char buf[64]{};
                const auto result = std::to_chars(buf, buf + sizeof(buf), json.numberValue(), std::chars_format::fixed);
                text = result.ec == std::errc{} ? std::string(buf, result.ptr) : json.dump();
            } else {
                text.clear();
            }
        }
    }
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

std::optional<std::string> XamlDesignDataSynthesizer::PlainSampleBindingPath(std::string_view markup) {
    const auto binding = TryParseBindingExpression(markup);
    if (!binding.valid || binding.hasExplicitSource || !binding.elementName.empty() ||
        !binding.converter.empty() || !binding.converterParam.empty() || binding.hasFallback ||
        !binding.stringFormat.empty() || binding.path.empty()) return std::nullopt;
    return binding.path;
}

std::string XamlDesignDataSynthesizer::ResolveBindingContextType(
    const aero::XamlDomDocument& dom, std::int32_t id,
    const std::vector<XamlBindingCandidate>& candidates) {
    auto decodeType = [](std::string_view type) {
        type = TrimSv(type);
        if (type.substr(0, 8) == "{x:Type " && type.back() == '}') {
            type = TrimSv(type.substr(8, type.size() - 9));
        }
        if (const auto colon = type.find(':'); colon != std::string_view::npos) type.remove_prefix(colon + 1);
        return std::string(type);
    };
    std::vector<const aero::XamlDomElement*> parents;
    for (auto* p = dom.GetElement(id); p; p = dom.GetElement(p->parentId)) parents.push_back(p);
    std::string type;
    for (auto it = parents.rbegin(); it != parents.rend(); ++it) {
        const auto& node = **it;
        const bool itemTemplate = node.localName == "DataTemplate" || node.localName == "HierarchicalDataTemplate";
        if (itemTemplate || node.localName == "ControlTemplate" ||
            node.localName == "ItemsPanelTemplate" || node.localName == "Style") type.clear();
        if (const auto authored = dom.GetAttributeValue(node.id, "x:DataType")) {
            type = decodeType(*authored);
            continue;
        }
        if (const auto design = dom.GetAttributeValue(node.id, "d:DataContext")) {
            auto markup = TrimSv(*design);
            if (markup.substr(0, 18) == "{d:DesignInstance " && markup.back() == '}') {
                markup = TrimSv(markup.substr(18, markup.size() - 19));
                markup = TrimSv(markup.substr(0, markup.find(',')));
                if (markup.substr(0, 5) == "Type=") markup.remove_prefix(5);
                type = decodeType(markup);
                continue;
            }
        }
        if (itemTemplate) {
            if (const auto dt = dom.GetAttributeValue(node.id, "DataType")) type = decodeType(*dt);
        }
        if (const auto dc = dom.GetAttributeValue(node.id, "DataContext")) {
            const auto bind = TryParseBindingExpression(*dc);
            if (!bind.valid || bind.hasExplicitSource || !bind.elementName.empty() || !bind.converter.empty()) {
                type.clear();
                continue;
            }
            auto path = std::string_view(bind.path);
            while (!type.empty() && !path.empty() && path != ".") {
                const auto dot = path.find('.');
                const auto member = path.substr(0, dot);
                const auto candidate = std::find_if(candidates.begin(), candidates.end(), [&](const auto& c) {
                    return c.vmClassName == type && c.memberKind == "Property" && c.memberName == member;
                });
                if (candidate == candidates.end()) { type.clear(); break; }
                type = decodeType(candidate->valueTypeName);
                if (dot == std::string_view::npos) break;
                path.remove_prefix(dot + 1);
            }
        } else if (HasPropertyElement(dom, node.id, "DataContext")) {
            type.clear();
        }
    }
    return type;
}

std::optional<std::string> XamlDesignDataSynthesizer::PatchBindingMarkup(
    std::string_view original,
    const std::unordered_map<std::string, std::string>& edits) {
    constexpr std::string_view head = "{Binding";
    const auto raw = TrimSv(original);
    if (raw.size() < head.size() + 1u || raw.substr(0, head.size()) != head || raw.back() != '}' ||
        (raw.size() != head.size() + 1u && !std::isspace(static_cast<unsigned char>(raw[head.size()])))) {
        return std::nullopt;
    }

    struct Clause {
        std::string_view segment;
        std::size_t equal = std::string_view::npos;
    };
    std::vector<Clause> clauses;
    const auto body = raw.substr(head.size(), raw.size() - head.size() - 1u);
    std::size_t start = 0u;
    std::size_t eq = std::string_view::npos;
    std::string nesting;
    char quote = '\0';
    for (std::size_t i = 0u; i < body.size(); ++i) {
        const char c = body[i];
        if (c == '\\' && i + 1u < body.size()) { ++i; continue; }
        if (quote != '\0') {
            if (c == quote) quote = '\0';
            continue;
        }
        if (c == '\'' || c == '"') quote = c;
        else if (c == '{' || c == '[') nesting.push_back(c);
        else if (c == '}' || c == ']') {
            if (nesting.empty() || nesting.back() != (c == '}' ? '{' : '[')) return std::nullopt;
            nesting.pop_back();
        } else if (nesting.empty() && c == '=' && eq == std::string_view::npos) {
            eq = i - start;
        } else if (nesting.empty() && c == ',') {
            clauses.push_back({body.substr(start, i - start), eq});
            start = i + 1u;
            eq = std::string_view::npos;
        }
    }
    if (quote != '\0' || !nesting.empty()) return std::nullopt;
    if (!TrimSv(body).empty()) clauses.push_back({body.substr(start), eq});
    if (edits.empty()) return std::string(original);

    auto quoteValue = [](std::string_view value, bool always) {
        if (!always && value.find_first_of(", \t\r\n'\"") == std::string_view::npos) {
            return std::string(value);
        }
        const char q = value.find('\'') == std::string_view::npos ? '\'' : '"';
        std::string out(1, q);
        for (const char c : value) {
            if (c == q || c == '\\') out.push_back('\\');
            out.push_back(c);
        }
        out.push_back(q);
        return out;
    };
    auto encode = [&](std::string_view key, std::string_view value) -> std::string {
        if (value.empty() || (key == "Mode" && value == "Default") ||
            (key == "Path" && value == ".")) return {};
        if (key == "RelativeSource" && value.front() != '{') return "{RelativeSource " + std::string(value) + "}";
        if (key == "Converter" && value.front() != '{') return "{StaticResource " + std::string(value) + "}";
        if (key == "StringFormat") {
            const std::string format = value.front() == '{' && value.substr(0, 2) != "{}"
                ? "{}" + std::string(value) : std::string(value);
            return quoteValue(format, true);
        }
        if (key == "FallbackValue" || key == "ConverterParameter") {
            if (value.front() == '{' && value.back() == '}') return std::string(value);
            return quoteValue(value, false);
        }
        if (key == "Path" && value.find(',') != std::string_view::npos &&
            value.find('[') == std::string_view::npos) return quoteValue(value, true);
        return std::string(value);
    };
    std::vector<std::string> updated;
    auto todo = edits;
    for (const auto& clause : clauses) {
        const auto seg = clause.segment;
        if (TrimSv(seg).empty()) return std::nullopt;
        const auto key = clause.equal == std::string_view::npos
            ? std::string("Path") : std::string(TrimSv(seg.substr(0, clause.equal)));
        const auto edit = todo.find(key);
        if (edit == todo.end()) {
            updated.emplace_back(seg);
            continue;
        }
        const auto value = encode(key, edit->second);
        todo.erase(edit);
        if (value.empty()) continue;
        const auto prior = TrimSv(clause.equal == std::string_view::npos ? seg : seg.substr(clause.equal + 1u));
        if (prior.empty()) return std::nullopt;
        const auto off = static_cast<std::size_t>(prior.data() - seg.data());
        updated.push_back(std::string(seg.substr(0, off)) + value + std::string(seg.substr(off + prior.size())));
    }
    for (const std::string key : {"Path", "Mode", "Source", "ElementName", "RelativeSource", "Converter",
                                  "ConverterParameter", "FallbackValue", "TargetNullValue", "StringFormat",
                                  "UpdateSourceTrigger"}) {
        const auto edit = todo.find(key);
        if (edit == todo.end()) continue;
        const auto value = encode(key, edit->second);
        if (!value.empty()) updated.push_back(" " + key + "=" + value);
    }
    std::string out(original.substr(0, static_cast<std::size_t>(raw.data() - original.data())));
    out += head;
    for (std::size_t i = 0; i < updated.size(); ++i) {
        if (i == 0u && !std::isspace(static_cast<unsigned char>(updated[i].front()))) out.push_back(' ');
        else if (i > 0u) out.push_back(',');
        out += updated[i];
    }
    out.push_back('}');
    out += original.substr(static_cast<std::size_t>(raw.data() - original.data()) + raw.size());
    return out;
}

bool XamlDesignDataSynthesizer::HasPropertyElement(
    const aero::XamlDomDocument& dom, std::int32_t id, std::string_view property) {
    const auto* owner = dom.GetElement(id);
    if (!owner) return false;
    for (const auto childId : owner->children) {
        const auto* child = dom.GetElement(childId);
        if (!child) continue;
        const auto dot = child->localName.find('.');
        if (dot == std::string::npos) continue;
        if (child->localName == property || child->localName.substr(dot + 1) == property) return true;
    }
    return false;
}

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
    const std::filesystem::path& xamlPath,
    std::string_view presetName) {
    if (projectRoot.empty() || xamlPath.empty()) return {};
    const auto relative = xamlPath.lexically_normal().lexically_relative(projectRoot.lexically_normal());
    if (relative.empty() || relative.has_root_path() || *relative.begin() == "..") return {};
    const auto preset = NormalizeDesignDataPresetName(presetName);
    if (preset.empty() || preset.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") !=
            std::string::npos) return {};
    const auto entry = relative / (preset + ".json");
    const auto authored = projectRoot / "ui" / "SampleData" / entry;
    const auto cache = projectRoot / ".aerocache" / "sample_data" / entry;
    std::error_code ec;
    if (std::filesystem::is_regular_file(authored, ec)) return authored;
    ec.clear();
    if (std::filesystem::is_regular_file(cache, ec)) return cache;
    // Legacy flat JSON files belong only to the direct ui/Foo.xaml layout.
    if (preset == "Default" && relative.parent_path() == "ui") {
        auto legacy = relative.filename();
        legacy.replace_extension(".json");
        ec.clear();
        // This directory historically also contained project-wide presets.
        // A document called Default/Empty/etc. must not acquire write access
        // to a shared preset merely because it has the same leaf name.
        const auto name = relative.stem().generic_u8string();
        const bool sharedPreset = EqualsIgnoreCase(name, "Default") || EqualsIgnoreCase(name, "Empty") ||
            EqualsIgnoreCase(name, "Legendary") || EqualsIgnoreCase(name, "LocalizationLong");
        const auto oldAuthored = projectRoot / "ui" / "SampleData" / legacy;
        if (!sharedPreset && std::filesystem::is_regular_file(oldAuthored, ec)) return oldAuthored;
        ec.clear();
        const auto oldCache = projectRoot / ".aerocache" / "sample_data" / legacy;
        if (std::filesystem::is_regular_file(oldCache, ec)) return oldCache;
    }
    return cache;
}

std::string XamlDesignDataSynthesizer::LoadSampleDataJson(
    const std::filesystem::path& projectRoot,
    const std::filesystem::path& xamlPath,
    std::string* outDatasetName,
    int* outFieldCount,
    std::string_view presetName) {
    const auto path = ResolveSampleDataJsonPath(projectRoot, xamlPath, presetName);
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

namespace {

bool IsDatasetRelativePath(const std::filesystem::path& path) {
    if (path.empty() || path.has_root_path() || !EqualsIgnoreCase(path.extension().generic_u8string(), ".json")) return false;
    auto segment = path.begin();
    if (segment == path.end()) return false;
    const auto top = (segment++)->generic_u8string();
    if (segment == path.end()) return false;
    if (EqualsIgnoreCase(top, "sampledata")) return true;
    const auto parent = (segment++)->generic_u8string();
    if (segment == path.end()) return false;
    return (EqualsIgnoreCase(top, "ui") && EqualsIgnoreCase(parent, "SampleData")) ||
           (EqualsIgnoreCase(top, ".aerocache") && EqualsIgnoreCase(parent, "sample_data"));
}

std::optional<std::string> ReadRawDataset(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path, ec))) return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) return std::nullopt;
    return data;
}

bool PublishDataset(
    const std::filesystem::path& projectRoot,
    const std::filesystem::path& target,
    std::string_view json,
    std::optional<std::string_view> expected,
    std::string* outError) {
    auto fail = [&](std::string msg) {
        if (outError) *outError = std::move(msg);
        return false;
    };
    if (outError) outError->clear();
    if (!XamlDesignDataSynthesizer::IsSampleDataJsonFile(projectRoot, target))
        return fail("No sample dataset location in this project");
    std::error_code ec;
    const auto root = std::filesystem::canonical(projectRoot, ec);
    if (ec) return fail("Cannot resolve the sample project directory: " + ec.message());
    const auto parent = std::filesystem::weakly_canonical(target.parent_path(), ec);
    const auto relative = target.lexically_normal().lexically_relative(projectRoot.lexically_normal());
    if (ec || parent != root / relative.parent_path())
        return fail("Sample dataset directory cannot be redirected outside its project location");
    std::string_view source = json;
    if (source.substr(0, 3) == "\xEF\xBB\xBF") source.remove_prefix(3);
    std::string parseError;
    const auto parsed = realscript::tooling::Json::parse(std::string(source), parseError);
    if (!parsed || !parsed->isObject()) {
        return fail("Sample dataset was not saved: expected a JSON object" +
                    (parseError.empty() ? std::string{} : ". " + parseError));
    }
    if (expected) {
        const auto disk = ReadRawDataset(target);
        if (!disk || *disk != *expected)
            return fail("Sample dataset changed on disk. Close and reopen it before saving; no data was replaced.");
        if (json == *expected) return true;
    } else {
        const auto status = std::filesystem::symlink_status(target, ec);
        if (std::filesystem::exists(status))
            return fail("Sample dataset already exists. Use Edit Sample Data JSON to change it; nothing was overwritten.");
    }

    ec.clear();
    std::filesystem::create_directories(parent, ec);
    if (ec) return fail("Cannot create the sample dataset directory: " + ec.message());
    static std::atomic<unsigned long long> nextId{0};
    std::filesystem::path tmp;
    bool opened = false;
    bool written = false;
#ifdef _WIN32
    const auto pid = ::GetCurrentProcessId();
    for (int attempt = 0; attempt < 16; ++attempt) {
        tmp = parent / (".aero-sample-" + std::to_string(pid) + "-" + std::to_string(nextId++) + ".tmp");
        const HANDLE file = ::CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            if (::GetLastError() == ERROR_FILE_EXISTS || ::GetLastError() == ERROR_ALREADY_EXISTS) continue;
            break;
        }
        opened = true;
        std::size_t offset = 0;
        while (offset < json.size()) {
            constexpr std::size_t chunk = 1u << 20;
            const DWORD bytes = static_cast<DWORD>(std::min(chunk, json.size() - offset));
            DWORD actual = 0;
            if (!::WriteFile(file, json.data() + offset, bytes, &actual, nullptr) || actual == 0) break;
            offset += actual;
        }
        written = offset == json.size() && ::FlushFileBuffers(file);
        if (!::CloseHandle(file)) written = false;
        break;
    }
#else
    const auto pid = ::getpid();
    for (int attempt = 0; attempt < 16; ++attempt) {
        tmp = parent / (".aero-sample-" + std::to_string(pid) + "-" + std::to_string(nextId++) + ".tmp");
        const int file = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
        if (file < 0) { if (errno == EEXIST) continue; break; }
        opened = true;
        std::size_t offset = 0;
        while (offset < json.size()) {
            constexpr std::size_t chunk = 1u << 20;
            const auto bytes = ::write(file, json.data() + offset, std::min(chunk, json.size() - offset));
            if (bytes < 0 && errno == EINTR) continue;
            if (bytes <= 0) break;
            offset += static_cast<std::size_t>(bytes);
        }
        written = offset == json.size() && ::fsync(file) == 0;
        if (::close(file) != 0) written = false;
        break;
    }
#endif
    if (!opened) return fail("Could not create a temporary sample dataset. The original is unchanged.");
    auto discard = [&] { std::error_code ignored; std::filesystem::remove(tmp, ignored); };
    if (!written) {
        discard();
        return fail("Could not write the sample dataset. The original is unchanged.");
    }
    if (expected) {
        // Check again just before replacing; the code tab's original bytes are
        // the baseline, not a fresh read taken at the start of this save.
        const auto disk = ReadRawDataset(target);
        if (!disk || *disk != *expected) {
            discard();
            return fail("Sample dataset changed on disk. Close and reopen it before saving; no data was replaced.");
        }
    }
#ifdef _WIN32
    const DWORD flags = MOVEFILE_WRITE_THROUGH | (expected ? MOVEFILE_REPLACE_EXISTING : 0);
    const bool ok = ::MoveFileExW(tmp.c_str(), target.c_str(), flags) != FALSE;
    if (!ok) ec = std::error_code(static_cast<int>(::GetLastError()), std::system_category());
#else
    if (expected) {
        std::filesystem::rename(tmp, target, ec);
    } else {
        // Link publishes a complete file while atomically refusing an existing
        // destination, unlike an ordinary POSIX rename.
        std::filesystem::create_hard_link(tmp, target, ec);
    }
    const bool ok = !ec;
#endif
    discard();
    if (!ok) {
        if (!expected) {
            std::error_code statusError;
            if (std::filesystem::exists(std::filesystem::symlink_status(target, statusError))) {
                return fail("Sample dataset already exists. Use Edit Sample Data JSON to change it; nothing was overwritten.");
            }
        }
        return fail("Could not publish the sample dataset; the original is unchanged. " + ec.message());
    }
    return true;
}

} // namespace

bool XamlDesignDataSynthesizer::IsSampleDataJsonFile(
    const std::filesystem::path& projectRoot, const std::filesystem::path& file) {
    return !projectRoot.empty() && !file.empty() &&
        IsDatasetRelativePath(file.lexically_normal().lexically_relative(projectRoot.lexically_normal()));
}

bool XamlDesignDataSynthesizer::CreateSampleDataJson(
    const std::filesystem::path& projectRoot,
    const std::filesystem::path& xamlPath,
    std::string_view jsonText,
    std::filesystem::path* outSavedPath,
    std::string* outError,
    std::string_view presetName) {
    const auto target = ResolveSampleDataJsonPath(projectRoot, xamlPath, presetName);
    if (!PublishDataset(projectRoot, target, jsonText, std::nullopt, outError)) return false;
    if (outSavedPath) *outSavedPath = target;
    return true;
}

bool XamlDesignDataSynthesizer::CreateAuthoredSampleDataJson(
    const std::filesystem::path& projectRoot,
    const std::filesystem::path& target,
    std::string_view jsonText,
    std::string* outError) {
    return PublishDataset(projectRoot, target, jsonText, std::nullopt, outError);
}

bool XamlDesignDataSynthesizer::ReplaceSampleDataJson(
    const std::filesystem::path& projectRoot,
    const std::filesystem::path& target,
    std::string_view jsonText,
    std::string_view expected,
    std::string* outError) {
    return PublishDataset(projectRoot, target, jsonText, expected, outError);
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

namespace {

std::vector<std::pair<std::string, std::string>> MockCollectionFields(
        const aero::XamlDomDocument& dom, std::string_view preset) {
    std::vector<std::pair<std::string, std::string>> output;
    std::unordered_set<std::string> seen;
    for (const auto& el : dom.Elements()) {
        const auto& tag = el.localName;
        if (tag != "ListBox" && tag != "ListView" && tag != "ItemsControl" && tag != "ComboBox") continue;
        const auto source = dom.GetAttributeValue(el.id, "ItemsSource");
        if (!source) continue;
        const auto binding = TryParseBindingExpression(*source);
        if (!binding.valid || binding.path.empty() || binding.path == "." ||
            binding.hasExplicitSource || !binding.elementName.empty() || !binding.converter.empty()) continue;

        bool scopeIsDocument = true;
        for (auto node = &el; node; node = dom.GetElement(node->parentId)) {
            if (node->localName == "DataTemplate" || node->localName == "ControlTemplate" ||
                node->localName == "ItemsPanelTemplate" || dom.FindAttribute(node->id, "DataContext") ||
                XamlDesignDataSynthesizer::HasPropertyElement(dom, node->id, "DataContext")) {
                scopeIsDocument = false;
                break;
            }
        }
        if (!scopeIsDocument || !seen.insert(binding.path).second) continue;
        if (preset == "Empty") {
            output.emplace_back(binding.path, "[]");
            continue;
        }

        struct Field { std::string path; std::string value; };
        std::vector<Field> fields;
        std::unordered_set<std::string> uniquePaths;
        const auto templateId = XamlTemplateAndResourceService::ResolveAuthoredTemplate(dom, el.id, true);
        const auto* templ = dom.GetElement(templateId);
        std::vector<std::int32_t> pending = templ ? templ->children : std::vector<std::int32_t>{};
        while (!pending.empty() && fields.size() < 24u) {
            const auto id = pending.back();
            pending.pop_back();
            const auto* part = dom.GetElement(id);
            if (!part || part->localName == "DataTemplate" || part->localName == "ControlTemplate" ||
                part->localName == "Style" || part->localName == "VisualStateGroup" ||
                part->localName == "Interaction.Triggers" || dom.FindAttribute(id, "DataContext")) continue;
            for (const auto& attr : part->attributes) {
                const auto b = TryParseBindingExpression(attr.value);
                if (!b.valid || b.path.empty() || b.path == "." || b.hasExplicitSource ||
                    !b.elementName.empty() || uniquePaths.count(b.path) != 0u) continue;
                const auto& p = attr.localName;
                if (p != "Text" && p != "Content" && p != "Source" && p != "ImageSource" &&
                    p != "ToolTip" && p != "Value" && p != "Visibility" && p != "IsChecked" &&
                    p != "Width" && p != "Height" && p != "Opacity" && p != "Foreground" &&
                    p != "Background") continue;
                uniquePaths.insert(b.path);
                std::string value;
                if (p == "Source" || p == "ImageSource") {
                    // Never invent a file URI or reuse an asset from an unrelated project.
                    value = "\"\"";
                } else if (aero::IsXamlBoolPropertyFor(part->localName, p) || p == "Visibility") {
                    value = "true";
                } else if (aero::IsXamlIntPropertyFor(part->localName, p) ||
                    aero::IsXamlFloatPropertyFor(part->localName, p) ||
                    b.stringFormat.find(":D") != std::string::npos ||
                    b.stringFormat.find(":F") != std::string::npos) {
                    value = p == "Opacity" ? "1" : (preset == "Legendary" ? "99" : "42");
                } else if (aero::IsXamlBrushPropertyFor(part->localName, p)) {
                    value = "\"#FF38BDF8\"";
                }
                fields.push_back({b.path, std::move(value)});
            }
            pending.insert(pending.end(), part->children.rbegin(), part->children.rend());
        }

        std::string rows = "[";
        for (int i = 1; i <= 3; ++i) {
            if (i != 1) rows += ',';
            const std::string label = (preset == "Legendary" ? "Legendary item " :
                preset == "LocalizationLong" ? "Extended localization sample item " : "Sample item ") +
                std::to_string(i);
            if (fields.empty()) {
                rows += '"' + EscapeJsonString(label) + '"';
                continue;
            }
            rows += '{';
            for (std::size_t f = 0u; f < fields.size(); ++f) {
                if (f != 0u) rows += ',';
                const auto& field = fields[f];
                rows += '"' + EscapeJsonString(field.path) + "\":";
                rows += field.value.empty() ? '"' + EscapeJsonString(label) + '"' : field.value;
            }
            rows += '}';
        }
        rows += ']';
        output.emplace_back(binding.path, std::move(rows));
    }
    return output;
}

} // namespace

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

    if (isValidJsonObject(baseSampleJson)) return std::string(baseSampleJson);
    if (outInvalidDiskJson && !TrimSv(baseSampleJson).empty()) *outInvalidDiskJson = true;

    // Project-level presets are defaults when this document has no dataset.
    if (!projectRoot.empty() && !normPreset.empty() &&
        normPreset.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos) {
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

    if (normPreset == "Default") return GenerateDefaultSampleJson(dom, vmCandidates);

    struct PresetField {
        std::string key;
        std::string rawJsonLiteral;
    };
    std::vector<PresetField> fields;
    std::unordered_set<std::string> emittedKeys;
    for (auto& [path, value] : MockCollectionFields(dom, normPreset)) {
        emittedKeys.insert(path);
        fields.push_back(PresetField{std::move(path), std::move(value)});
    }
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
            if (targetProp == "ItemsSource") val = "[]";
            else if (isBool) val = "false";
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
    for (auto& [path, value] : MockCollectionFields(dom, "Default")) {
        emittedKeys.insert(path);
        fields.push_back(MockField{std::move(path), std::move(value)});
    }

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
    SampleFields fields;
    std::string error;
    const auto sample = SampleJson::parse(std::string(SkipSampleJsonBom(sampleJsonText)), error);
    if (sample && sample->isObject()) fields.Read(*sample);
    return std::move(fields.values);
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
    if (const auto parsed = realscript::tooling::Json::parse(std::string(SkipSampleJsonBom(baseSampleJson)), parseErr);
        parsed.has_value() && parsed->isObject()) {
        for (const auto& [k, v] : parsed->objectValue()) {
            keyToIndex[k] = ordered.size();
            ordered.emplace_back(k, v.dump());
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

namespace {

const SampleJson* ResolveSamplePath(const SampleJson* value, std::string_view path) {
    path = TrimSv(path);
    if (path.empty() || path == ".") return value;
    while (value && !path.empty()) {
        if (value->isObject()) {
            const auto& fields = value->objectValue();
            // Preserve compatibility with older flat sample keys.
            if (const auto exact = fields.find(std::string(path)); exact != fields.end()) return &exact->second;
            const auto next = path.find_first_of(".[");
            if (next == std::string_view::npos || next == 0u) return nullptr;
            const auto member = fields.find(std::string(path.substr(0, next)));
            if (member == fields.end()) return nullptr;
            value = &member->second;
            path.remove_prefix(next);
        } else if (value->isArray() && path.front() == '[') {
            const auto end = path.find(']');
            if (end == std::string_view::npos || end <= 1u) return nullptr;
            std::size_t index = 0u;
            const auto parsed = std::from_chars(path.data() + 1u, path.data() + end, index);
            if (parsed.ec != std::errc{} || parsed.ptr != path.data() + end ||
                index >= value->arrayValue().size()) return nullptr;
            value = &value->arrayValue()[index];
            path.remove_prefix(end + 1u);
        } else {
            return nullptr;
        }
        if (!path.empty() && path.front() == '.') {
            path.remove_prefix(1u);
            if (path.empty() || path.front() == '[') return nullptr;
        } else if (!path.empty() && path.front() != '[') {
            return nullptr;
        }
    }
    return value;
}

std::vector<const SampleJson*> ResolveSampleScopes(const aero::XamlDomDocument& dom, const SampleJson* root) {
    std::vector<const SampleJson*> scopes(dom.ElementCount(), nullptr);
    for (const auto& el : dom.Elements()) {
        auto& scope = scopes[static_cast<std::size_t>(el.id)];
        scope = el.parentId >= 0 ? scopes[static_cast<std::size_t>(el.parentId)] : root;
        if (el.localName == "DataTemplate" || el.localName == "HierarchicalDataTemplate" ||
            el.localName == "ControlTemplate" || el.localName == "ItemsPanelTemplate" ||
            el.localName == "ResourceDictionary" || el.localName == "Style" ||
            XamlDesignDataSynthesizer::HasPropertyElement(dom, el.id, "DataContext")) {
            scope = nullptr;
            continue;
        }
        // Inline data context binds against the inherited context, not the
        // context the binding itself will establish for the visual subtree.
        if (const auto value = dom.GetAttributeValue(el.id, "DataContext")) {
            const auto binding = TryParseBindingExpression(*value);
            scope = binding.valid && !binding.hasExplicitSource && binding.elementName.empty() && binding.converter.empty()
                ? ResolveSamplePath(scope, binding.path) : nullptr;
        }
    }
    return scopes;
}

std::optional<std::string> ReadSampleScalar(const SampleJson* scope, std::string_view path) {
    const auto* value = ResolveSamplePath(scope, path);
    if (!value || value->isObject() || value->isArray()) return std::nullopt;
    SampleFields scalar;
    scalar.Read(*value);
    return scalar.values.at(".");
}

void ResolvePreviewAttributes(
    aero::XamlDomDocument& previewDom,
    const SampleJson* sampleRoot,
    bool enableSampleData) {
    const auto scopes = ResolveSampleScopes(previewDom, sampleRoot);
    // Apply root `d:DesignWidth` / `d:DesignHeight` to preview root so responsive Artboard resize renders 1:1
    const std::int32_t rootId = previewDom.RootElementId();
    if (rootId >= 0) {
        const auto metrics = XamlDesignDataSynthesizer::ReadDesignMetrics(previewDom);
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
        std::vector<std::pair<std::string, std::string>> designOverrides;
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
                    designOverrides.emplace_back(std::string(dLocal), attr.value);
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
                // ItemsSource cannot be assigned an inspector summary such as "[20 items]".
                if (targetLocal == "ItemsSource" || targetLocal == "DataContext" || bind.hasExplicitSource) continue;
                if (bind.valid && bind.elementName.empty()) {
                    if (const auto value = ReadSampleScalar(scopes[idx], bind.path)) {
                        attrOverrides.emplace_back(
                            attr.rawName,
                            CoerceSampleForTargetAttr(
                                targetLocal,
                                bind.converter,
                                ApplySimpleStringFormat(bind.stringFormat, *value)));
                    } else if (scopes[idx] != nullptr && bind.hasFallback) {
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
                    const std::int32_t srcId = previewDom.FindElementByName(bind.elementName);
                    if (srcId >= 0) {
                        if (const auto sv = previewDom.GetAttributeValue(srcId, elemPropPath)) {
                            const auto nestedBind = TryParseBindingExpression(*sv);
                            if (nestedBind.valid && !nestedBind.hasExplicitSource && nestedBind.elementName.empty()) {
                                if (const auto val = ReadSampleScalar(scopes[static_cast<std::size_t>(srcId)], nestedBind.path)) {
                                    resolvedElemVal = *val;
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
                }
            }
        }

        for (const auto& dName : dAttrsToStrip) {
            (void)previewDom.RemoveAttributeInPlace(elemId, dName, nullptr);
        }
        for (const auto& [propName, resolvedVal] : attrOverrides) {
            (void)previewDom.SetAttributeInPlace(elemId, propName, resolvedVal, nullptr);
        }
        for (const auto& [propName, resolvedVal] : designOverrides) {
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
}

// Materialize only in the temporary preview. Resolve rows before scalar
// substitution so a page-level Title cannot overwrite an item's Title.
struct PreviewList {
    std::int32_t id;
    std::int32_t inlineTemplate;
    std::string rows;
};

std::vector<PreviewList> BuildPreviewLists(
    const aero::XamlDomDocument& dom, const SampleJson* sampleRoot,
    const XamlDesignDataSynthesizer::PreviewItemTemplateResolver& externalItemTemplate) {
    std::vector<PreviewList> lists;
    if (!sampleRoot) return lists;
    const auto scopes = ResolveSampleScopes(dom, sampleRoot);
    for (const auto& el : dom.Elements()) {
        const auto& tag = el.localName;
        if (tag != "ListBox" && tag != "ListView" && tag != "ItemsControl" && tag != "ComboBox") continue;
        const auto source = dom.GetAttributeValue(el.id, "ItemsSource");
        if (!source) continue;
        const auto bind = TryParseBindingExpression(*source);
        if (!bind.valid || bind.hasExplicitSource || !bind.elementName.empty() || !bind.converter.empty()) continue;
        const auto* data = ResolveSamplePath(scopes[static_cast<std::size_t>(el.id)], bind.path);
        if (!data || !data->isArray()) continue;

        // Do not inject page-level rows into a different template data context,
        // or combine sample data with an explicitly authored Items collection.
        bool skip = false;
        for (auto p = dom.GetElement(el.parentId); p; p = dom.GetElement(p->parentId)) {
            if (p->localName == "DataTemplate" || p->localName == "ControlTemplate") skip = true;
        }
        PreviewList list{el.id, -1, {}};
        for (const auto id : el.children) {
            const auto* child = dom.GetElement(id);
            if (!child) continue;
            const auto& name = child->localName;
            if (name.find('.') == std::string::npos || name == tag + ".Items") skip = true;
            if (name == tag + ".ItemTemplate") list.inlineTemplate = id;
        }
        if (skip) continue;

        const auto& items = data->arrayValue();
        if (!items.empty()) {
            const auto* tpl = dom.GetElement(
                XamlTemplateAndResourceService::ResolveAuthoredTemplate(dom, el.id, true));
            std::string snippet;
            if (tpl) {
                for (const auto id : tpl->children) {
                    const auto* root = dom.GetElement(id);
                    if (root && root->localName.find('.') == std::string::npos) {
                        snippet = dom.SourceText().substr(root->fullSpan.startOffset, root->fullSpan.Length());
                        break;
                    }
                }
            } else if (externalItemTemplate && list.inlineTemplate < 0 &&
                       dom.FindAttribute(el.id, "ItemTemplate")) {
                snippet = externalItemTemplate(dom, el.id);
            } else if (list.inlineTemplate < 0 && !dom.FindAttribute(el.id, "ItemTemplate") &&
                       std::none_of(items.begin(), items.end(), [](const auto& item) {
                           return item.isObject() || item.isArray();
                       })) {
                snippet = R"(<TextBlock Text="{Binding}"/>)";
            }
            aero::XamlDomDocument rowTemplate;
            if (snippet.empty() || !aero::XamlDomDocument::Parse(snippet, rowTemplate)) continue;

            // Keep the artboard bounded for large project sample files.
            constexpr std::size_t kMaxPreviewRows = 100u;
            for (std::size_t i = 0; i < std::min(items.size(), kMaxPreviewRows); ++i) {
                auto visual = rowTemplate;
                ResolvePreviewAttributes(visual, &items[i], true);
                // These are edit-mode paint proxies, not live template instances.
                // They have no row namescope and must not attach input or replay
                // a namescoped storyboard once per sample row on the artboard.
                std::vector<aero::XamlTextPatch> rowEdits;
                const auto behavior = [](const auto& node) {
                    return node.localName == "VisualStateManager.VisualStateGroups" ||
                        node.localName == "Interaction.Triggers" || node.localName == "Interaction.Behaviors";
                };
                for (const auto& node : visual.Elements()) {
                    bool insideRemoved = false;
                    for (auto p = visual.GetElement(node.parentId); p; p = visual.GetElement(p->parentId)) {
                        if (behavior(*p)) { insideRemoved = true; break; }
                    }
                    if (insideRemoved) continue;
                    if (behavior(node)) {
                        rowEdits.push_back({node.fullSpan.startOffset, node.fullSpan.Length(), {}});
                        continue;
                    }
                    for (const char* attr : {"x:Name", "Name"}) {
                        if (auto patch = visual.BuildRemoveAttributePatch(node.id, attr)) rowEdits.push_back(*patch);
                    }
                }
                list.rows += aero::XamlDomDocument::ApplyPatches(visual.SourceText(), std::move(rowEdits));
                list.rows += '\n';
            }
        }
        lists.push_back(std::move(list));
    }
    return lists;
}

// Design-only interpretation: no converter execution, no implicit sources,
// no fallback zero for missing data, and no lookups across XAML namescopes.
const aero::XamlDomElement* PreviewScopedName(const aero::XamlDomDocument& dom,
    std::int32_t scope, std::string_view name) {
    if (name.empty() || scope < 0) return nullptr;
    const aero::XamlDomElement* match = nullptr;
    for (const auto& node : dom.Elements()) {
        if (dom.GetAttributeValue(node.id, "x:Name").value_or(
                dom.GetAttributeValue(node.id, "Name").value_or("")) != name ||
            xaml_ops::NameScopeOf(dom, node.id) != scope) continue;
        if (match != nullptr) return nullptr;
        match = &node;
    }
    return match;
}

std::optional<double> ReadPreviewSum(const aero::XamlDomDocument& dom,
    const std::vector<const SampleJson*>& scopes, std::int32_t owner,
    const aero::XamlDomElement& multi) {
    constexpr std::size_t kMaxInputs = 16;
    constexpr double kMaxValue = 1e12;
    if (multi.localName != "MultiBinding" || !multi.attributes.empty() ||
        multi.children.size() < 2 || multi.children.size() > kMaxInputs + 1u) return std::nullopt;
    const auto scope = xaml_ops::NameScopeOf(dom, owner);
    const aero::XamlDomElement* converter = nullptr;
    std::vector<double> values;
    for (auto id : multi.children) {
        const auto* input = dom.GetElement(id);
        if (!input) return std::nullopt;
        if (input->localName == "MultiBinding.Converter") {
            if (converter || input->children.size() != 1u || !input->attributes.empty()) return std::nullopt;
            converter = dom.GetElement(input->children.front());
            if (!converter || converter->localName != "MathConverter" ||
                converter->prefix.empty() || converter->attributes.size() != 1u || !converter->children.empty())
                return std::nullopt;
            const auto alias = "xmlns:" + converter->prefix;
            std::string_view uri;
            for (auto* node = converter; node; node = dom.GetElement(node->parentId)) {
                const auto ns = dom.GetAttributeValue(node->id, alias);
                if (ns) { uri = *ns; break; }
            }
            if (uri != "clr-namespace:AeroGUIExtensions") return std::nullopt;
            continue;
        }
        if (input->localName != "Binding" || !input->prefix.empty() ||
            !input->children.empty()) return std::nullopt;
        for (const auto& attr : input->attributes) {
            if (attr.rawName != "Path" && attr.rawName != "ElementName" &&
                !(attr.rawName == "Mode" && attr.value == "OneWay")) return std::nullopt;
        }
        auto path = dom.GetAttributeValue(id, "Path").value_or("");
        if (path.empty() || path.size() > 160u) return std::nullopt;
        const auto name = dom.GetAttributeValue(id, "ElementName");
        auto* source = scopes[static_cast<std::size_t>(owner)];
        if (name) {
            const auto* target = PreviewScopedName(dom, scope, *name);
            constexpr std::string_view content = "Content.";
            if (!target || path.substr(0, content.size()) != content ||
                dom.FindAttribute(target->id, "d:Content")) return std::nullopt;
            const auto bound = dom.GetAttributeValue(target->id, "Content");
            const auto base = bound ? XamlDesignDataSynthesizer::PlainSampleBindingPath(*bound) : std::nullopt;
            if (!base) return std::nullopt;
            source = ResolveSamplePath(scopes[static_cast<std::size_t>(target->id)], *base);
            path.remove_prefix(content.size());
        }
        const auto* value = ResolveSamplePath(source, path);
        if (!value || !value->isNumber() || !std::isfinite(value->numberValue()) ||
            std::fabs(value->numberValue()) > kMaxValue) return std::nullopt;
        values.push_back(value->numberValue());
    }
    if (!converter || values.empty()) return std::nullopt;
    auto expr = TrimSv(dom.GetAttributeValue(converter->id, "Expression").value_or(""));
    if (expr.size() > 160u) return std::nullopt;
    if (expr.substr(0, 2) == "{}") expr = TrimSv(expr.substr(2));
    unsigned int seen = 0;
    double sum = 0;
    for (std::size_t i = 0; i < values.size(); ++i) {
        expr = TrimSv(expr);
        if (expr.empty() || expr.front() != '{') return std::nullopt;
        const auto end = expr.find('}');
        if (end == std::string_view::npos || end < 2u || end > 3u) return std::nullopt;
        std::size_t index = 0;
        const auto parsed = std::from_chars(expr.data() + 1, expr.data() + end, index);
        if (parsed.ec != std::errc{} || parsed.ptr != expr.data() + end || index >= values.size() ||
            (seen & (1u << index))) return std::nullopt;
        seen |= 1u << index;
        sum += values[index];
        expr = TrimSv(expr.substr(end + 1u));
        if (i + 1u < values.size()) {
            if (expr.empty() || expr.front() != '+') return std::nullopt;
            expr.remove_prefix(1u);
        }
    }
    return expr.empty() && std::isfinite(sum) ? std::optional<double>{sum} : std::nullopt;
}

bool IsTemplatedNumericSource(std::string_view raw, std::string_view property) {
    const auto binding = TryParseBindingExpression(raw);
    return binding.valid && binding.hasExplicitSource && binding.elementName.empty() &&
        binding.converter.empty() && binding.path == "(" + std::string(property) + ")" &&
        raw.find("RelativeSource={RelativeSource TemplatedParent}") != std::string_view::npos;
}

bool IsAnimatedNumericText(const aero::XamlDomDocument& tpl, const ParsedBindingClause& text,
                           std::string_view property) {
    if (!text.valid || text.hasExplicitSource || !text.converter.empty() ||
        text.path != "MaxHeight" || text.elementName.empty()) return false;
    const auto root = tpl.RootElementId();
    const auto* reference = PreviewScopedName(tpl, root, text.elementName);
    if (!reference || reference->localName != "Decorator" ||
        !IsTemplatedNumericSource(tpl.GetAttributeValue(reference->id, "MaxWidth").value_or(""), property))
        return false;
    unsigned int matching = 0;
    for (const auto& track : tpl.Elements()) {
        if (track.localName != "DoubleAnimationUsingKeyFrames" || track.children.empty() ||
            xaml_ops::NameScopeOf(tpl, track.id) != root ||
            tpl.GetAttributeValue(track.id, "Storyboard.TargetName") != text.elementName) continue;
        const auto path = tpl.GetAttributeValue(track.id, "Storyboard.TargetProperty").value_or("");
        if (path != "MaxHeight" && path != "(FrameworkElement.MaxHeight)") continue;
        const auto to = TryParseBindingExpression(
            tpl.GetAttributeValue(track.children.back(), "Value").value_or(""));
        if (!to.valid || to.hasExplicitSource || !to.converter.empty() ||
            to.elementName != text.elementName || to.path != "MaxWidth") return false;
        ++matching;
    }
    return matching == 1u;
}

std::string BakeNumericReadout(std::string text, std::string_view property, double sum) {
    aero::XamlDomDocument tpl;
    if (!aero::XamlDomDocument::Parse(text, tpl)) return {};
    const auto root = tpl.RootElementId();
    const auto* node = tpl.GetElement(root);
    if (!node || node->localName != "ControlTemplate") return {};
    const aero::XamlDomElement* visual = nullptr;
    for (const auto id : node->children) {
        const auto* child = tpl.GetElement(id);
        if (!child || child->localName.find('.') != std::string::npos) continue;
        if (visual) return {};
        visual = child;
    }
    if (!visual) return {};
    const aero::XamlDomElement* display = nullptr;
    if (visual->localName == "TextBlock") {
        display = visual;
    } else if (visual->localName == "Grid" && visual->attributes.empty()) {
        for (const auto id : visual->children) {
            const auto* child = tpl.GetElement(id);
            if (!child) continue;
            if (child->localName == "Interaction.Triggers") continue;
            if (child->localName == "Decorator" && child->children.empty()) continue;
            if (child->localName != "TextBlock" || display) return {};
            display = child;
        }
    }
    if (!display || !display->children.empty() || tpl.FindAttribute(display->id, "d:Text")) return {};
    const auto raw = tpl.GetAttributeValue(display->id, "Text").value_or("");
    const auto binding = TryParseBindingExpression(raw);
    if (!IsTemplatedNumericSource(raw, property) && !IsAnimatedNumericText(tpl, binding, property))
        return {};

    char number[64]{};
    const auto formatted = std::to_chars(number, number + sizeof(number), sum);
    if (formatted.ec != std::errc{}) return {};
    const auto scalar = std::string_view(number, static_cast<std::size_t>(formatted.ptr - number));
    std::string value(scalar);
    const auto& fmt = binding.stringFormat;
    if (!fmt.empty()) {
        if (fmt.size() != 2u || fmt.front() != 'F' || fmt.back() < '0' || fmt.back() > '6') return {};
        value = ApplySimpleStringFormat("{0:" + fmt + "}", scalar);
    }
    // Clone the real presentation node without relying on a ControlTemplate
    // instance or its runtime measuring-animation. Preserve the owner below.
    aero::XamlDomDocument readout;
    if (!aero::XamlDomDocument::Parse(text.substr(display->fullSpan.startOffset, display->fullSpan.Length()), readout))
        return {};
    for (const auto* field : {"x:Name", "Name"})
        if (readout.FindAttribute(readout.RootElementId(), field))
            (void)readout.RemoveAttributeInPlace(readout.RootElementId(), field, nullptr);
    if (!readout.SetAttributeInPlace(readout.RootElementId(), "Text", value, nullptr)) return {};
    return readout.SourceText();
}

struct PreviewScalarControl {
    std::int32_t id;
    std::string readout;
};

std::vector<PreviewScalarControl> BuildPreviewScalarControls(const aero::XamlDomDocument& dom,
    const SampleJson* sampleRoot, const XamlDesignDataSynthesizer::PreviewItemTemplateResolver& projectTemplate) {
    std::vector<PreviewScalarControl> result;
    if (!sampleRoot || !projectTemplate) return result;
    const auto scopes = ResolveSampleScopes(dom, sampleRoot);
    for (const auto& owner : dom.Elements()) {
        if (owner.localName != "Control" || !owner.prefix.empty() ||
            !scopes[static_cast<std::size_t>(owner.id)]) continue;
        if (result.size() >= 32u) break;
        const aero::XamlDomElement* custom = nullptr;
        bool ambiguous = false;
        for (auto id : owner.children) {
            const auto* child = dom.GetElement(id);
            if (!child) continue;
            if (child->localName.substr(0, 7) != "Custom.") { ambiguous = true; break; }
            if (custom) { ambiguous = true; break; }
            custom = child;
        }
        if (ambiguous || !custom || custom->children.size() != 1u ||
            dom.FindAttribute(owner.id, custom->localName)) continue;
        const auto* multi = dom.GetElement(custom->children.front());
        if (!multi) continue;
        const auto value = ReadPreviewSum(dom, scopes, owner.id, *multi);
        if (!value) continue;
        auto baked = BakeNumericReadout(projectTemplate(dom, owner.id), custom->localName, *value);
        if (!baked.empty()) result.push_back({owner.id, std::move(baked)});
    }
    return result;
}

struct PreviewContent {
    std::int32_t id;
    std::string propertyElement;
};

std::vector<PreviewContent> BuildPreviewContents(const aero::XamlDomDocument& dom,
    const SampleJson* sampleRoot, const XamlDesignDataSynthesizer::PreviewItemTemplateResolver& projectTemplate) {
    std::vector<PreviewContent> contents;
    if (!sampleRoot || !projectTemplate) return contents;
    const auto scopes = ResolveSampleScopes(dom, sampleRoot);
    for (const auto& owner : dom.Elements()) {
        if (owner.localName != "ContentControl" || scopes[static_cast<std::size_t>(owner.id)] == nullptr) continue;
        if (contents.size() >= 100u) break;
        const auto content = dom.GetAttributeValue(owner.id, "Content");
        if (!content || dom.FindAttribute(owner.id, "d:Content") ||
            dom.FindAttribute(owner.id, "ContentTemplateSelector")) continue;
        const auto bind = TryParseBindingExpression(*content);
        if (!bind.valid || bind.hasExplicitSource || !bind.elementName.empty() || !bind.converter.empty()) continue;
        const auto* data = ResolveSamplePath(scopes[static_cast<std::size_t>(owner.id)], bind.path);
        if (!data || !data->isObject()) continue;
        bool inlineContent = false;
        for (const auto id : owner.children) {
            const auto* child = dom.GetElement(id);
            if (child && (child->localName == "ContentControl.Content" ||
                          child->localName == "ContentControl.ContentTemplate" ||
                          child->localName == "ContentControl.ContentTemplateSelector" ||
                          child->localName.find('.') == std::string::npos)) inlineContent = true;
        }
        if (inlineContent) continue;

        auto snippet = projectTemplate(dom, owner.id);
        aero::XamlDomDocument tpl;
        if (!aero::XamlDomDocument::Parse(snippet, tpl)) continue;
        const auto* root = tpl.GetElement(tpl.RootElementId());
        if (!root || root->localName != "DataTemplate") continue;
        std::vector<aero::XamlTextPatch> changes;
        for (const char* name : {"x:Key", "DataType", "x:DataType"})
            if (auto patch = tpl.BuildRemoveAttributePatch(root->id, name)) changes.push_back(*patch);
        for (const auto id : root->children) {
            const auto* child = tpl.GetElement(id);
            if (!child || child->localName.find('.') != std::string::npos) continue;
            aero::XamlDomDocument visual;
            if (!aero::XamlDomDocument::Parse(snippet.substr(child->fullSpan.startOffset, child->fullSpan.Length()), visual))
                break;
            ResolvePreviewAttributes(visual, data, true);
            std::vector<aero::XamlTextPatch> inert;
            for (const auto& node : visual.Elements()) {
                if (node.localName != "VisualStateManager.VisualStateGroups" &&
                    node.localName != "Interaction.Triggers" && node.localName != "Interaction.Behaviors") continue;
                const auto offset = node.fullSpan.startOffset;
                if (!inert.empty() && offset < inert.back().replaceStart + inert.back().replaceLength) continue;
                inert.push_back({offset, node.fullSpan.Length(), {}});
            }
            auto baked = aero::XamlDomDocument::ApplyPatches(visual.SourceText(), std::move(inert));
            changes.push_back({child->fullSpan.startOffset, child->fullSpan.Length(), std::move(baked)});
            // Keep local Resources and inner names within the true DataTemplate namescope.
            auto full = aero::XamlDomDocument::ApplyPatches(snippet, std::move(changes));
            contents.push_back({owner.id, "<ContentControl.ContentTemplate>" + full + "</ContentControl.ContentTemplate>"});
            break;
        }
    }
    return contents;
}

} // namespace

std::optional<std::string> xaml_ops::BuildIsolatedItemPreview(
    std::string_view visual, const aero::XamlDomDocument& consumerDocument,
    std::int32_t consumerId, std::string_view designJson) {
    if (!consumerDocument.GetElement(consumerId)) return std::nullopt;
    const auto source = consumerDocument.GetAttributeValue(consumerId, "ItemsSource");
    if (!source) return std::nullopt;
    const auto bind = TryParseBindingExpression(*source);
    if (!bind.valid || bind.hasExplicitSource || !bind.elementName.empty() || !bind.converter.empty()) return std::nullopt;

    std::string err;
    const auto sample = SampleJson::parse(std::string(SkipSampleJsonBom(designJson)), err);
    if (!sample || !sample->isObject()) return std::nullopt;
    const auto scopes = ResolveSampleScopes(consumerDocument, &*sample);
    const auto* scope = scopes[static_cast<std::size_t>(consumerId)];
    const auto* list = ResolveSamplePath(scope, bind.path);
    if (!list || !list->isArray()) return std::nullopt;
    auto row = list->arrayValue().end();
    if (const auto selected = consumerDocument.GetAttributeValue(consumerId, "SelectedIndex")) {
        auto literal = TrimSv(*selected);
        std::optional<std::string> boundIndex;
        const auto indexBind = TryParseBindingExpression(literal);
        if (indexBind.valid && !indexBind.hasExplicitSource && indexBind.elementName.empty() && indexBind.converter.empty()) {
            boundIndex = ReadSampleScalar(scope, indexBind.path);
            if (boundIndex) literal = TrimSv(*boundIndex);
        }
        std::size_t index = 0;
        if (!literal.empty()) {
            const auto conv = std::from_chars(literal.data(), literal.data() + literal.size(), index);
            if (conv.ec == std::errc{} && conv.ptr == literal.data() + literal.size() &&
                index < list->arrayValue().size() && !list->arrayValue()[index].isNull() && !list->arrayValue()[index].isArray())
                row = list->arrayValue().begin() + static_cast<std::ptrdiff_t>(index);
        }
    }
    if (row == list->arrayValue().end()) {
        row = std::find_if(list->arrayValue().begin(), list->arrayValue().end(),
            [](const auto& item) { return !item.isNull() && !item.isArray(); });
    }
    aero::XamlDomDocument dom;
    if (!aero::XamlDomDocument::Parse(visual, dom) || dom.RootElementId() < 0) return std::nullopt;
    // Empty really is empty: do not substitute fallback page-level fields into a row.
    ResolvePreviewAttributes(dom, row == list->arrayValue().end() ? nullptr : &*row, true);
    return dom.SourceText();
}

std::string XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(
    std::string_view rawXaml,
    std::string_view sampleJsonText,
    bool enableSampleData) {
    return BuildDesignTimePreviewXaml(rawXaml, sampleJsonText, enableSampleData, {});
}

std::string XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(
    std::string_view rawXaml, std::string_view sampleJsonText, bool enableSampleData,
    const PreviewItemTemplateResolver& externalItemTemplate) {
    aero::XamlDomDocument dom;
    if (!aero::XamlDomDocument::Parse(rawXaml, dom) || dom.RootElementId() < 0) return std::string(rawXaml);

    std::string error;
    const auto sample = enableSampleData ? SampleJson::parse(std::string(SkipSampleJsonBom(sampleJsonText)), error) : std::nullopt;
    const auto* root = sample && sample->isObject() ? &*sample : nullptr;
    const auto lists = BuildPreviewLists(dom, root, externalItemTemplate);
    const auto contents = BuildPreviewContents(dom, root, externalItemTemplate);
    const auto scalars = BuildPreviewScalarControls(dom, root, externalItemTemplate);
    ResolvePreviewAttributes(dom, root, enableSampleData);
    if (lists.empty() && contents.empty() && scalars.empty()) return dom.SourceText();

    // Scalar changes preserve element IDs. Batch structural patches against
    // refreshed spans, including removal of the template for explicit [] so
    // the workbench's legacy three-item fallback won't re-populate the list.
    std::vector<aero::XamlTextPatch> edits;
    for (const auto& list : lists) {
        if (!list.rows.empty()) {
            auto insert = dom.BuildInsertChildPatch(list.id, list.rows);
            if (!insert) continue;
            edits.push_back(std::move(*insert));
        }
        for (const char* attr : {"ItemsSource", "ItemTemplate"}) {
            if (auto patch = dom.BuildRemoveAttributePatch(list.id, attr)) edits.push_back(*patch);
        }
        if (const auto* prop = dom.GetElement(list.inlineTemplate)) {
            edits.push_back({prop->fullSpan.startOffset, prop->fullSpan.Length(), {}});
        }
    }
    for (const auto& scalar : scalars) {
        const auto* owner = dom.GetElement(scalar.id);
        aero::XamlDomDocument label;
        if (!owner || !aero::XamlDomDocument::Parse(scalar.readout, label)) continue;
        const auto id = label.RootElementId();
        for (const auto& attr : owner->attributes) {
            const auto& p = attr.rawName;
            if (p == "x:Name" || p == "Name" || p == "Width" || p == "Height" ||
                p == "MinWidth" || p == "MinHeight" || p == "MaxWidth" || p == "MaxHeight" ||
                p == "Margin" || p == "HorizontalAlignment" || p == "VerticalAlignment" ||
                p == "Visibility" || p == "Opacity" || p == "Foreground" ||
                p == "FontSize" || p == "FontWeight" || p == "FontStyle" || p == "FontFamily" ||
                p.rfind("Grid.", 0) == 0 || p.rfind("Canvas.", 0) == 0 || p == "Panel.ZIndex") {
                (void)label.SetAttributeInPlace(id, p, attr.value, nullptr);
            }
        }
        edits.push_back({owner->fullSpan.startOffset, owner->fullSpan.Length(), label.SourceText()});
    }
    for (const auto& content : contents) {
        auto insert = dom.BuildInsertChildPatch(content.id, content.propertyElement);
        if (!insert) continue;
        edits.push_back(std::move(*insert));
        // ContentPresenter realizes an explicit DataTemplate for null content.
        // Only the temporary rendering tree discards the unresolved object Binding.
        for (const char* name : {"Content", "ContentTemplate"}) {
            if (auto patch = dom.BuildRemoveAttributePatch(content.id, name)) edits.push_back(*patch);
        }
    }
    return aero::XamlDomDocument::ApplyPatches(dom.SourceText(), std::move(edits));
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
