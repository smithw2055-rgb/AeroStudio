#include "aero_studio/core/EditorCommandBus.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <sstream>

namespace aero_studio {

namespace {

[[nodiscard]] std::string EscapeKvValue(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8u);
    for (char ch : s) {
        if (ch == '\\') {
            out += "\\\\";
        } else if (ch == '\n') {
            out += "\\n";
        } else if (ch == '\r') {
            out += "\\r";
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

[[nodiscard]] std::string UnescapeKvValue(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1u < s.size()) {
            const char next = s[i + 1u];
            if (next == '\\') {
                out.push_back('\\');
                ++i;
                continue;
            }
            if (next == 'n') {
                out.push_back('\n');
                ++i;
                continue;
            }
            if (next == 'r') {
                out.push_back('\r');
                ++i;
                continue;
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

[[nodiscard]] bool ParseBoolToken(std::string_view v) noexcept {
    return v == "1" || v == "true" || v == "True" || v == "TRUE";
}

[[nodiscard]] std::int64_t ParseIntToken(std::string_view v, std::int64_t fallback = 0) noexcept {
    if (v.empty()) return fallback;
    std::int64_t val = fallback;
    const auto [ptr, ec] = std::from_chars(v.data(), v.data() + v.size(), val);
    return (ec == std::errc{} && ptr == v.data() + v.size()) ? val : fallback;
}

[[nodiscard]] std::uint64_t ParseUint64Token(std::string_view v, std::uint64_t fallback = 0) noexcept {
    if (v.empty()) return fallback;
    std::uint64_t val = fallback;
    const auto [ptr, ec] = std::from_chars(v.data(), v.data() + v.size(), val);
    return (ec == std::errc{} && ptr == v.data() + v.size()) ? val : fallback;
}

[[nodiscard]] double ParseDoubleToken(std::string_view v, double fallback = 0.0) noexcept {
    if (v.empty()) return fallback;
    std::string tmp(v);
    char* endPtr = nullptr;
    const double val = std::strtod(tmp.c_str(), &endPtr);
    if (endPtr != tmp.c_str() + tmp.size() || !std::isfinite(val)) {
        return fallback;
    }
    return val;
}

[[nodiscard]] std::vector<std::uint64_t> ParseUint64Csv(std::string_view csv) {
    std::vector<std::uint64_t> out;
    std::size_t pos = 0;
    while (pos < csv.size()) {
        const std::size_t comma = csv.find(',', pos);
        const std::string_view tok = (comma == std::string_view::npos)
            ? csv.substr(pos)
            : csv.substr(pos, comma - pos);
        if (!tok.empty()) {
            const std::uint64_t id = ParseUint64Token(tok, 0u);
            if (id != 0u) out.push_back(id);
        }
        if (comma == std::string_view::npos) break;
        pos = comma + 1u;
    }
    return out;
}

} // namespace

void EditorCommandPayload::SetExtraString(std::string key, std::string value) {
    extras[std::move(key)] = std::move(value);
}

void EditorCommandPayload::SetExtraBool(std::string key, bool value) {
    extras[std::move(key)] = value;
}

void EditorCommandPayload::SetExtraInt(std::string key, std::int64_t value) {
    extras[std::move(key)] = value;
}

void EditorCommandPayload::SetExtraDouble(std::string key, double value) {
    extras[std::move(key)] = value;
}

std::string EditorCommandPayload::GetExtraString(std::string_view key, std::string_view fallback) const {
    const auto it = extras.find(std::string(key));
    if (it == extras.end()) return std::string(fallback);
    if (const auto* s = std::get_if<std::string>(&it->second)) return *s;
    if (const auto* b = std::get_if<bool>(&it->second)) return *b ? "true" : "false";
    if (const auto* i = std::get_if<std::int64_t>(&it->second)) return std::to_string(*i);
    if (const auto* d = std::get_if<double>(&it->second)) return std::to_string(*d);
    return std::string(fallback);
}

bool EditorCommandPayload::GetExtraBool(std::string_view key, bool fallback) const {
    const auto it = extras.find(std::string(key));
    if (it == extras.end()) return fallback;
    if (const auto* b = std::get_if<bool>(&it->second)) return *b;
    if (const auto* i = std::get_if<std::int64_t>(&it->second)) return *i != 0;
    if (const auto* d = std::get_if<double>(&it->second)) return *d != 0.0;
    if (const auto* s = std::get_if<std::string>(&it->second)) return ParseBoolToken(*s);
    return fallback;
}

std::int64_t EditorCommandPayload::GetExtraInt(std::string_view key, std::int64_t fallback) const {
    const auto it = extras.find(std::string(key));
    if (it == extras.end()) return fallback;
    if (const auto* i = std::get_if<std::int64_t>(&it->second)) return *i;
    if (const auto* d = std::get_if<double>(&it->second)) return static_cast<std::int64_t>(*d);
    if (const auto* b = std::get_if<bool>(&it->second)) return *b ? 1 : 0;
    if (const auto* s = std::get_if<std::string>(&it->second)) return ParseIntToken(*s, fallback);
    return fallback;
}

double EditorCommandPayload::GetExtraDouble(std::string_view key, double fallback) const {
    const auto it = extras.find(std::string(key));
    if (it == extras.end()) return fallback;
    if (const auto* d = std::get_if<double>(&it->second)) return *d;
    if (const auto* i = std::get_if<std::int64_t>(&it->second)) return static_cast<double>(*i);
    if (const auto* b = std::get_if<bool>(&it->second)) return *b ? 1.0 : 0.0;
    if (const auto* s = std::get_if<std::string>(&it->second)) return ParseDoubleToken(*s, fallback);
    return fallback;
}

bool EditorCommandPayload::FromJson(const realscript::tooling::Json& obj, EditorCommandPayload& outPayload) {
    if (!obj.isObject()) return false;
    outPayload = EditorCommandPayload{};

    if (const auto* v = obj.find("entityId"); v && v->isNumber()) outPayload.entityId = static_cast<std::uint64_t>(std::max<std::int64_t>(0, v->integerValue(0)));
    if (const auto* v = obj.find("parentEntityId"); v && v->isNumber()) outPayload.parentEntityId = static_cast<std::uint64_t>(std::max<std::int64_t>(0, v->integerValue(0)));
    if (const auto* v = obj.find("entityIds"); v && v->isArray()) {
        for (const auto& elem : v->arrayValue()) {
            if (elem.isNumber()) {
                const auto id = static_cast<std::uint64_t>(std::max<std::int64_t>(0, elem.integerValue(0)));
                if (id != 0u) outPayload.entityIds.push_back(id);
            }
        }
    }

    if (const auto* v = obj.find("propPath"); v && v->isString()) outPayload.propPath = v->stringValue();
    if (const auto* v = obj.find("valueKind"); v && v->isString()) outPayload.valueKind = v->stringValue();
    if (const auto* v = obj.find("editPhase"); v && v->isNumber()) outPayload.editPhase = static_cast<int>(v->integerValue(1));
    if (const auto* v = obj.find("floatVal"); v && v->isNumber()) outPayload.floatVal = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("boolVal"); v && v->isBool()) outPayload.boolVal = v->boolValue(false);
    if (const auto* v = obj.find("textPayload"); v && v->isString()) outPayload.textPayload = v->stringValue();
    if (const auto* v = obj.find("xamlPayload"); v && v->isString()) outPayload.xamlPayload = v->stringValue();
    if (const auto* v = obj.find("assetPath"); v && v->isString()) outPayload.assetPath = v->stringValue();
    if (const auto* v = obj.find("componentName"); v && v->isString()) outPayload.componentName = v->stringValue();
    if (const auto* v = obj.find("signalName"); v && v->isString()) outPayload.signalName = v->stringValue();

    if (const auto* v = obj.find("pointerX"); v && v->isNumber()) outPayload.pointerX = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("pointerY"); v && v->isNumber()) outPayload.pointerY = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("rectX0"); v && v->isNumber()) outPayload.rectX0 = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("rectY0"); v && v->isNumber()) outPayload.rectY0 = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("rectX1"); v && v->isNumber()) outPayload.rectX1 = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("rectY1"); v && v->isNumber()) outPayload.rectY1 = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("button"); v && v->isNumber()) outPayload.button = static_cast<int>(v->integerValue(0));
    if (const auto* v = obj.find("modifiers"); v && v->isNumber()) outPayload.modifiers = static_cast<int>(v->integerValue(0));
    if (const auto* v = obj.find("wheelDelta"); v && v->isNumber()) outPayload.wheelDelta = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("keyCode"); v && v->isNumber()) outPayload.keyCode = static_cast<std::uint16_t>(std::max<std::int64_t>(0, v->integerValue(0)));
    if (const auto* v = obj.find("inputAction"); v && v->isString()) outPayload.inputAction = v->stringValue();

    if (const auto* v = obj.find("codeLine"); v && v->isNumber()) outPayload.codeLine = static_cast<int>(v->integerValue(0));
    if (const auto* v = obj.find("codeCol"); v && v->isNumber()) outPayload.codeCol = static_cast<int>(v->integerValue(0));
    if (const auto* v = obj.find("rewindIndex"); v && v->isNumber()) outPayload.rewindIndex = static_cast<int>(v->integerValue(0));
    if (const auto* v = obj.find("sequencerTime"); v && v->isNumber()) outPayload.sequencerTime = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("breakpointLine"); v && v->isNumber()) outPayload.breakpointLine = static_cast<int>(v->integerValue(0));
    if (const auto* v = obj.find("breakpointLines"); v && v->isString()) outPayload.breakpointLines = v->stringValue();
    if (const auto* v = obj.find("watchExpr"); v && v->isString()) outPayload.watchExpr = v->stringValue();
    if (const auto* v = obj.find("dapPort"); v && v->isNumber()) outPayload.dapPort = static_cast<int>(v->integerValue(4711));

    if (const auto* v = obj.find("projectName"); v && v->isString()) outPayload.projectName = v->stringValue();
    if (const auto* v = obj.find("projectDir"); v && v->isString()) outPayload.projectDir = v->stringValue();
    if (const auto* v = obj.find("startupScene"); v && v->isString()) outPayload.startupScene = v->stringValue();
    if (const auto* v = obj.find("useOfpa"); v && v->isBool()) outPayload.useOfpa = v->boolValue(false);
    if (const auto* v = obj.find("physicsLayerIndex"); v && v->isNumber()) outPayload.physicsLayerIndex = static_cast<int>(v->integerValue(-1));
    if (const auto* v = obj.find("physicsLayerName"); v && v->isString()) outPayload.physicsLayerName = v->stringValue();
    if (const auto* v = obj.find("newInputAction"); v && v->isString()) outPayload.newInputAction = v->stringValue();
    if (const auto* v = obj.find("newInputKeys"); v && v->isString()) outPayload.newInputKeys = v->stringValue();

    if (const auto* v = obj.find("graphNodeKind"); v && v->isString()) outPayload.graphNodeKind = v->stringValue();
    if (const auto* v = obj.find("graphNodeId"); v && v->isString()) outPayload.graphNodeId = v->stringValue();
    if (const auto* v = obj.find("graphFromNode"); v && v->isString()) outPayload.graphFromNode = v->stringValue();
    if (const auto* v = obj.find("graphToNode"); v && v->isString()) outPayload.graphToNode = v->stringValue();
    if (const auto* v = obj.find("graphFromPin"); v && v->isString()) outPayload.graphFromPin = v->stringValue();
    if (const auto* v = obj.find("graphToPin"); v && v->isString()) outPayload.graphToPin = v->stringValue();
    if (const auto* v = obj.find("graphLinkLabel"); v && v->isString()) outPayload.graphLinkLabel = v->stringValue();

    if (const auto* v = obj.find("xamlClickX"); v && v->isNumber()) outPayload.xamlClickX = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("xamlClickY"); v && v->isNumber()) outPayload.xamlClickY = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("xamlResizeDx"); v && v->isNumber()) outPayload.xamlResizeDx = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("xamlResizeDy"); v && v->isNumber()) outPayload.xamlResizeDy = static_cast<float>(v->numberValue(0.0));
    if (const auto* v = obj.find("xamlHandleIndex"); v && v->isNumber()) outPayload.xamlHandleIndex = static_cast<int>(v->integerValue(7));

    if (const auto* ex = obj.find("extras"); ex && ex->isObject()) {
        for (const auto& [k, v] : ex->objectValue()) {
            if (v.isBool()) {
                outPayload.extras[k] = v.boolValue();
            } else if (v.isNumber()) {
                const double d = v.numberValue();
                const auto i = v.integerValue();
                if (static_cast<double>(i) == d) {
                    outPayload.extras[k] = i;
                } else {
                    outPayload.extras[k] = d;
                }
            } else if (v.isString()) {
                outPayload.extras[k] = v.stringValue();
            }
        }
    }
    return true;
}

realscript::tooling::Json EditorCommandPayload::ToJson() const {
    using realscript::tooling::Json;
    Json::Object root;
    if (entityId != 0u) root["entityId"] = Json(static_cast<std::int64_t>(entityId));
    if (parentEntityId != 0u) root["parentEntityId"] = Json(static_cast<std::int64_t>(parentEntityId));
    if (!entityIds.empty()) {
        Json::Array arr;
        arr.reserve(entityIds.size());
        for (std::uint64_t id : entityIds) {
            arr.emplace_back(static_cast<std::int64_t>(id));
        }
        root["entityIds"] = Json(std::move(arr));
    }
    if (!propPath.empty()) root["propPath"] = Json(propPath);
    if (valueKind != "float") root["valueKind"] = Json(valueKind);
    if (editPhase != 1) root["editPhase"] = Json(editPhase);
    if (floatVal != 0.0f) root["floatVal"] = Json(static_cast<double>(floatVal));
    if (boolVal) root["boolVal"] = Json(boolVal);
    if (!textPayload.empty()) root["textPayload"] = Json(textPayload);
    if (!xamlPayload.empty()) root["xamlPayload"] = Json(xamlPayload);
    if (!assetPath.empty()) root["assetPath"] = Json(assetPath);
    if (!componentName.empty()) root["componentName"] = Json(componentName);
    if (!signalName.empty()) root["signalName"] = Json(signalName);

    if (pointerX != 0.0f) root["pointerX"] = Json(static_cast<double>(pointerX));
    if (pointerY != 0.0f) root["pointerY"] = Json(static_cast<double>(pointerY));
    if (rectX0 != 0.0f) root["rectX0"] = Json(static_cast<double>(rectX0));
    if (rectY0 != 0.0f) root["rectY0"] = Json(static_cast<double>(rectY0));
    if (rectX1 != 0.0f) root["rectX1"] = Json(static_cast<double>(rectX1));
    if (rectY1 != 0.0f) root["rectY1"] = Json(static_cast<double>(rectY1));
    if (button != 0) root["button"] = Json(button);
    if (modifiers != 0) root["modifiers"] = Json(modifiers);
    if (wheelDelta != 0.0f) root["wheelDelta"] = Json(static_cast<double>(wheelDelta));
    if (keyCode != 0u) root["keyCode"] = Json(static_cast<int>(keyCode));
    if (!inputAction.empty()) root["inputAction"] = Json(inputAction);

    if (codeLine != 0) root["codeLine"] = Json(codeLine);
    if (codeCol != 0) root["codeCol"] = Json(codeCol);
    if (rewindIndex != 0) root["rewindIndex"] = Json(rewindIndex);
    if (sequencerTime != 0.0f) root["sequencerTime"] = Json(static_cast<double>(sequencerTime));
    if (breakpointLine != 0) root["breakpointLine"] = Json(breakpointLine);
    if (!breakpointLines.empty()) root["breakpointLines"] = Json(breakpointLines);
    if (!watchExpr.empty()) root["watchExpr"] = Json(watchExpr);
    if (dapPort != 4711) root["dapPort"] = Json(dapPort);

    if (!projectName.empty()) root["projectName"] = Json(projectName);
    if (!projectDir.empty()) root["projectDir"] = Json(projectDir);
    if (!startupScene.empty()) root["startupScene"] = Json(startupScene);
    if (useOfpa) root["useOfpa"] = Json(useOfpa);
    if (physicsLayerIndex != -1) root["physicsLayerIndex"] = Json(physicsLayerIndex);
    if (!physicsLayerName.empty()) root["physicsLayerName"] = Json(physicsLayerName);
    if (!newInputAction.empty()) root["newInputAction"] = Json(newInputAction);
    if (!newInputKeys.empty()) root["newInputKeys"] = Json(newInputKeys);

    if (!graphNodeKind.empty()) root["graphNodeKind"] = Json(graphNodeKind);
    if (!graphNodeId.empty()) root["graphNodeId"] = Json(graphNodeId);
    if (!graphFromNode.empty()) root["graphFromNode"] = Json(graphFromNode);
    if (!graphToNode.empty()) root["graphToNode"] = Json(graphToNode);
    if (!graphFromPin.empty()) root["graphFromPin"] = Json(graphFromPin);
    if (!graphToPin.empty()) root["graphToPin"] = Json(graphToPin);
    if (!graphLinkLabel.empty()) root["graphLinkLabel"] = Json(graphLinkLabel);

    if (xamlClickX != 0.0f) root["xamlClickX"] = Json(static_cast<double>(xamlClickX));
    if (xamlClickY != 0.0f) root["xamlClickY"] = Json(static_cast<double>(xamlClickY));
    if (xamlResizeDx != 0.0f) root["xamlResizeDx"] = Json(static_cast<double>(xamlResizeDx));
    if (xamlResizeDy != 0.0f) root["xamlResizeDy"] = Json(static_cast<double>(xamlResizeDy));
    if (xamlHandleIndex != 7) root["xamlHandleIndex"] = Json(xamlHandleIndex);

    if (!extras.empty()) {
        Json::Object exObj;
        for (const auto& [k, v] : extras) {
            std::visit([&](const auto& val) {
                exObj[k] = Json(val);
            }, v);
        }
        root["extras"] = Json(std::move(exObj));
    }
    return Json(std::move(root));
}

std::string EditorCommandPayload::EncodeKeyValue() const {
    std::ostringstream ss;
    auto emitStr = [&](std::string_view k, std::string_view v) {
        ss << k << '=' << EscapeKvValue(v) << '\n';
    };
    auto emitFloat = [&](std::string_view k, float v) {
        ss << k << '=' << v << '\n';
    };
    auto emitInt = [&](std::string_view k, std::int64_t v) {
        ss << k << '=' << v << '\n';
    };
    auto emitBool = [&](std::string_view k, bool v) {
        ss << k << '=' << (v ? '1' : '0') << '\n';
    };

    if (entityId != 0u) emitInt("entityId", static_cast<std::int64_t>(entityId));
    if (parentEntityId != 0u) emitInt("parentEntityId", static_cast<std::int64_t>(parentEntityId));
    if (!entityIds.empty()) {
        std::ostringstream ids;
        for (std::size_t i = 0; i < entityIds.size(); ++i) {
            if (i > 0) ids << ',';
            ids << entityIds[i];
        }
        emitStr("entityIds", ids.str());
    }
    if (!propPath.empty()) emitStr("propPath", propPath);
    if (valueKind != "float") emitStr("valueKind", valueKind);
    if (editPhase != 1) emitInt("editPhase", editPhase);
    if (floatVal != 0.0f) emitFloat("floatVal", floatVal);
    if (boolVal) emitBool("boolVal", boolVal);
    if (!textPayload.empty()) emitStr("textPayload", textPayload);
    if (!xamlPayload.empty()) emitStr("xamlPayload", xamlPayload);
    if (!assetPath.empty()) emitStr("assetPath", assetPath);
    if (!componentName.empty()) emitStr("componentName", componentName);
    if (!signalName.empty()) emitStr("signalName", signalName);

    if (pointerX != 0.0f) emitFloat("pointerX", pointerX);
    if (pointerY != 0.0f) emitFloat("pointerY", pointerY);
    if (rectX0 != 0.0f) emitFloat("rectX0", rectX0);
    if (rectY0 != 0.0f) emitFloat("rectY0", rectY0);
    if (rectX1 != 0.0f) emitFloat("rectX1", rectX1);
    if (rectY1 != 0.0f) emitFloat("rectY1", rectY1);
    if (button != 0) emitInt("button", button);
    if (modifiers != 0) emitInt("modifiers", modifiers);
    if (wheelDelta != 0.0f) emitFloat("wheelDelta", wheelDelta);
    if (keyCode != 0u) emitInt("keyCode", keyCode);
    if (!inputAction.empty()) emitStr("inputAction", inputAction);

    if (codeLine != 0) emitInt("codeLine", codeLine);
    if (codeCol != 0) emitInt("codeCol", codeCol);
    if (rewindIndex != 0) emitInt("rewindIndex", rewindIndex);
    if (sequencerTime != 0.0f) emitFloat("sequencerTime", sequencerTime);
    if (breakpointLine != 0) emitInt("breakpointLine", breakpointLine);
    if (!breakpointLines.empty()) emitStr("breakpointLines", breakpointLines);
    if (!watchExpr.empty()) emitStr("watchExpr", watchExpr);
    if (dapPort != 4711) emitInt("dapPort", dapPort);

    if (!projectName.empty()) emitStr("projectName", projectName);
    if (!projectDir.empty()) emitStr("projectDir", projectDir);
    if (!startupScene.empty()) emitStr("startupScene", startupScene);
    if (useOfpa) emitBool("useOfpa", useOfpa);
    if (physicsLayerIndex != -1) emitInt("physicsLayerIndex", physicsLayerIndex);
    if (!physicsLayerName.empty()) emitStr("physicsLayerName", physicsLayerName);
    if (!newInputAction.empty()) emitStr("newInputAction", newInputAction);
    if (!newInputKeys.empty()) emitStr("newInputKeys", newInputKeys);

    if (!graphNodeKind.empty()) emitStr("graphNodeKind", graphNodeKind);
    if (!graphNodeId.empty()) emitStr("graphNodeId", graphNodeId);
    if (!graphFromNode.empty()) emitStr("graphFromNode", graphFromNode);
    if (!graphToNode.empty()) emitStr("graphToNode", graphToNode);
    if (!graphFromPin.empty()) emitStr("graphFromPin", graphFromPin);
    if (!graphToPin.empty()) emitStr("graphToPin", graphToPin);
    if (!graphLinkLabel.empty()) emitStr("graphLinkLabel", graphLinkLabel);

    if (xamlClickX != 0.0f) emitFloat("xamlClickX", xamlClickX);
    if (xamlClickY != 0.0f) emitFloat("xamlClickY", xamlClickY);
    if (xamlResizeDx != 0.0f) emitFloat("xamlResizeDx", xamlResizeDx);
    if (xamlResizeDy != 0.0f) emitFloat("xamlResizeDy", xamlResizeDy);
    if (xamlHandleIndex != 7) emitInt("xamlHandleIndex", xamlHandleIndex);

    std::vector<std::string> extraKeys;
    extraKeys.reserve(extras.size());
    for (const auto& [k, _] : extras) extraKeys.push_back(k);
    std::sort(extraKeys.begin(), extraKeys.end());
    for (const auto& k : extraKeys) {
        const auto& val = extras.at(k);
        if (const auto* s = std::get_if<std::string>(&val)) {
            emitStr("extra." + k, *s);
        } else if (const auto* b = std::get_if<bool>(&val)) {
            emitBool("extra." + k, *b);
        } else if (const auto* i = std::get_if<std::int64_t>(&val)) {
            emitInt("extra." + k, *i);
        } else if (const auto* d = std::get_if<double>(&val)) {
            ss << "extra." << k << '=' << *d << '\n';
        }
    }
    return ss.str();
}

bool EditorCommandPayload::DecodeKeyValue(std::string_view encoded, EditorCommandPayload& outPayload) {
    outPayload = EditorCommandPayload{};
    if (encoded.empty()) return true;

    std::size_t pos = 0;
    while (pos < encoded.size()) {
        std::size_t nl = encoded.find('\n', pos);
        const std::string_view line = (nl == std::string_view::npos)
            ? encoded.substr(pos)
            : encoded.substr(pos, nl - pos);
        if (!line.empty()) {
            const std::size_t eq = line.find('=');
            if (eq == std::string_view::npos) {
                return false;
            }
            const std::string_view k = line.substr(0, eq);
            const std::string v = UnescapeKvValue(line.substr(eq + 1u));

            if (k == "entityId") outPayload.entityId = ParseUint64Token(v);
            else if (k == "parentEntityId") outPayload.parentEntityId = ParseUint64Token(v);
            else if (k == "entityIds") outPayload.entityIds = ParseUint64Csv(v);
            else if (k == "propPath") outPayload.propPath = v;
            else if (k == "valueKind") outPayload.valueKind = v;
            else if (k == "editPhase") outPayload.editPhase = static_cast<int>(ParseIntToken(v, 1));
            else if (k == "floatVal") outPayload.floatVal = static_cast<float>(ParseDoubleToken(v));
            else if (k == "boolVal") {
                outPayload.boolVal = ParseBoolToken(v);
                outPayload.extras["hasBoolVal"] = true;
            }
            else if (k == "textPayload") outPayload.textPayload = v;
            else if (k == "xamlPayload") outPayload.xamlPayload = v;
            else if (k == "assetPath") outPayload.assetPath = v;
            else if (k == "componentName") outPayload.componentName = v;
            else if (k == "signalName") outPayload.signalName = v;
            else if (k == "pointerX") outPayload.pointerX = static_cast<float>(ParseDoubleToken(v));
            else if (k == "pointerY") outPayload.pointerY = static_cast<float>(ParseDoubleToken(v));
            else if (k == "rectX0") outPayload.rectX0 = static_cast<float>(ParseDoubleToken(v));
            else if (k == "rectY0") outPayload.rectY0 = static_cast<float>(ParseDoubleToken(v));
            else if (k == "rectX1") outPayload.rectX1 = static_cast<float>(ParseDoubleToken(v));
            else if (k == "rectY1") outPayload.rectY1 = static_cast<float>(ParseDoubleToken(v));
            else if (k == "button") outPayload.button = static_cast<int>(ParseIntToken(v));
            else if (k == "modifiers") outPayload.modifiers = static_cast<int>(ParseIntToken(v));
            else if (k == "wheelDelta") outPayload.wheelDelta = static_cast<float>(ParseDoubleToken(v));
            else if (k == "keyCode") outPayload.keyCode = static_cast<std::uint16_t>(std::max<std::int64_t>(0, ParseIntToken(v)));
            else if (k == "inputAction") outPayload.inputAction = v;
            else if (k == "codeLine") outPayload.codeLine = static_cast<int>(ParseIntToken(v));
            else if (k == "codeCol") outPayload.codeCol = static_cast<int>(ParseIntToken(v));
            else if (k == "rewindIndex") outPayload.rewindIndex = static_cast<int>(ParseIntToken(v));
            else if (k == "sequencerTime") outPayload.sequencerTime = static_cast<float>(ParseDoubleToken(v));
            else if (k == "breakpointLine") outPayload.breakpointLine = static_cast<int>(ParseIntToken(v));
            else if (k == "breakpointLines") outPayload.breakpointLines = v;
            else if (k == "watchExpr") outPayload.watchExpr = v;
            else if (k == "dapPort") outPayload.dapPort = static_cast<int>(ParseIntToken(v, 4711));
            else if (k == "projectName") outPayload.projectName = v;
            else if (k == "projectDir") outPayload.projectDir = v;
            else if (k == "startupScene") outPayload.startupScene = v;
            else if (k == "useOfpa") outPayload.useOfpa = ParseBoolToken(v);
            else if (k == "physicsLayerIndex") outPayload.physicsLayerIndex = static_cast<int>(ParseIntToken(v, -1));
            else if (k == "physicsLayerName") outPayload.physicsLayerName = v;
            else if (k == "newInputAction") outPayload.newInputAction = v;
            else if (k == "newInputKeys") outPayload.newInputKeys = v;
            else if (k == "graphNodeKind") outPayload.graphNodeKind = v;
            else if (k == "graphNodeId") outPayload.graphNodeId = v;
            else if (k == "graphFromNode") outPayload.graphFromNode = v;
            else if (k == "graphToNode") outPayload.graphToNode = v;
            else if (k == "graphFromPin") outPayload.graphFromPin = v;
            else if (k == "graphToPin") outPayload.graphToPin = v;
            else if (k == "graphLinkLabel") outPayload.graphLinkLabel = v;
            else if (k == "xamlClickX") outPayload.xamlClickX = static_cast<float>(ParseDoubleToken(v));
            else if (k == "xamlClickY") outPayload.xamlClickY = static_cast<float>(ParseDoubleToken(v));
            else if (k == "xamlResizeDx") outPayload.xamlResizeDx = static_cast<float>(ParseDoubleToken(v));
            else if (k == "xamlResizeDy") outPayload.xamlResizeDy = static_cast<float>(ParseDoubleToken(v));
            else if (k == "xamlHandleIndex") outPayload.xamlHandleIndex = static_cast<int>(ParseIntToken(v, 7));
            else if (k.size() > 6 && k.substr(0, 6) == "extra.") {
                outPayload.extras[std::string(k.substr(6))] = v;
            } else {
                outPayload.extras[std::string(k)] = v;
            }
        }
        if (nl == std::string_view::npos) break;
        pos = nl + 1u;
    }
    return true;
}

void EditorCommandBus::RegisterHandler(std::string commandId, EditorCommandHandler handler) {
    handlers_[std::move(commandId)] = std::move(handler);
}

void EditorCommandBus::RegisterPrefixHandler(std::string prefix, EditorCommandPrefixHandler handler) {
    for (auto& [existingPrefix, existingFn] : prefixHandlers_) {
        if (existingPrefix == prefix) {
            existingFn = std::move(handler);
            return;
        }
    }
    prefixHandlers_.emplace_back(std::move(prefix), std::move(handler));
}

bool EditorCommandBus::UnregisterHandler(std::string_view commandId) {
    return handlers_.erase(std::string(commandId)) > 0u;
}

bool EditorCommandBus::UnregisterPrefixHandler(std::string_view prefix) {
    const auto it = std::remove_if(
        prefixHandlers_.begin(),
        prefixHandlers_.end(),
        [&](const auto& pair) { return pair.first == prefix; });
    if (it == prefixHandlers_.end()) return false;
    prefixHandlers_.erase(it, prefixHandlers_.end());
    return true;
}

bool EditorCommandBus::HasHandler(std::string_view commandId) const {
    if (handlers_.find(std::string(commandId)) != handlers_.end()) {
        return true;
    }
    for (const auto& [prefix, _] : prefixHandlers_) {
        if (commandId.size() >= prefix.size() && commandId.substr(0, prefix.size()) == prefix) {
            return true;
        }
    }
    return false;
}

bool EditorCommandBus::Dispatch(std::string_view commandId, const EditorCommandPayload& payload) {
    ++dispatchedCount_;
    if (const auto it = handlers_.find(std::string(commandId)); it != handlers_.end() && it->second) {
        return it->second(payload);
    }
    for (const auto& [prefix, fn] : prefixHandlers_) {
        if (commandId.size() >= prefix.size() && commandId.substr(0, prefix.size()) == prefix && fn) {
            return fn(commandId, payload);
        }
    }
    return false;
}

void EditorCommandBus::Enqueue(std::string commandId, EditorCommandPayload payload) {
    queue_.push_back(QueuedCommand{std::move(commandId), std::move(payload)});
}

std::size_t EditorCommandBus::EnqueueFromJsonArray(std::string_view jsonText, std::string* outError) {
    std::string parseErr;
    const auto parsed = realscript::tooling::Json::parse(std::string(jsonText), parseErr);
    if (!parsed.has_value() || !parsed->isArray()) {
        if (outError) *outError = "Invalid command queue JSON array: " + parseErr;
        return 0u;
    }
    std::size_t added = 0u;
    for (const auto& item : parsed->arrayValue()) {
        if (!item.isObject()) continue;
        const auto* cmdVal = item.find("cmd");
        if (!cmdVal) cmdVal = item.find("command");
        if (!cmdVal || !cmdVal->isString() || cmdVal->stringValue().empty()) continue;
        EditorCommandPayload payload{};
        if (const auto* payloadVal = item.find("payload"); payloadVal && payloadVal->isObject()) {
            (void)EditorCommandPayload::FromJson(*payloadVal, payload);
        }
        queue_.push_back(QueuedCommand{cmdVal->stringValue(), std::move(payload)});
        ++added;
    }
    return added;
}

std::size_t EditorCommandBus::FlushQueue() {
    std::vector<QueuedCommand> pending = std::move(queue_);
    queue_.clear();
    std::size_t handledCount = 0u;
    for (const auto& q : pending) {
        if (Dispatch(q.commandId, q.payload)) {
            ++handledCount;
        }
    }
    return handledCount;
}

std::vector<std::string> EditorCommandBus::RegisteredCommandIds() const {
    std::vector<std::string> ids;
    ids.reserve(handlers_.size());
    for (const auto& [k, _] : handlers_) {
        ids.push_back(k);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

} // namespace aero_studio
