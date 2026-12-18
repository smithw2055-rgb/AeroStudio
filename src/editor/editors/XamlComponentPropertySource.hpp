#pragma once

#include "XamlProjectComponents.hpp"
#include "realscript/syntax/Syntax.h"

namespace aero_studio::xaml_components {

struct PropertyContext {
    std::string scriptRel;
    std::string stringProps;
};

inline PropertyContext GetPropertyContext(
    const std::filesystem::path& project, const aero::XamlDomDocument& dom, std::int32_t selected) {
    const auto* el = dom.GetElement(selected);
    if (!el || project.empty()) return {};
    auto type = ProjectClassOf(dom, *el);
    if (type.empty() && selected == dom.RootElementId() && el->localName == "UserControl") {
        type = dom.GetAttributeValue(selected, "x:Class").value_or("");
    }
    const auto dot = type.rfind('.');
    if (dot == std::string::npos) return {};
    const auto defs = LoadIndex(project);
    const auto found = defs.find(type);
    if (found == defs.end() || found->second.size() != 1) return {};
    const auto path = ScriptFor(found->second.front());
    if (path.empty()) return {};
    std::error_code ec;
    const auto rel = std::filesystem::relative(path, project, ec);
    if (ec || rel.empty() || rel.is_absolute() || *rel.begin() == "..") return {};

    const auto text = ReadBounded(path);
    if (text.empty()) return {};
    using namespace realscript;
    const realscript::text::SourceText source(text, Utf8(path));
    diagnostics::DiagnosticBag errors;
    syntax::Parser reader(source, errors);
    const auto unit = reader.parseCompilationUnit();
    if (errors.hasErrors() || !unit.moduleDeclaration || unit.moduleDeclaration->fullName() != type.substr(0, dot))
        return {};
    std::set<std::string> props;
    const auto has = [](const auto& modifiers, syntax::SyntaxKind kind) {
        for (const auto& token : modifiers) if (token.kind == kind) return true;
        return false;
    };
    for (const auto& cls : unit.classes) {
        if (cls.identifierToken.text != type.substr(dot + 1) || cls.identifierToken.missing ||
            !has(cls.modifiers, syntax::SyntaxKind::PublicKeyword)) continue;
        for (const auto& p : cls.properties) {
            const auto t = source.view(p.type.span());
            const bool supportedType = t == "string" || t == "int" || t == "float" || t == "double" ||
                t == "bool" || t == "Brush" || t == "Color" || t == "Visibility";
            if (!p.getter || !p.setter || p.identifierToken.missing || !Ident(p.identifierToken.text) ||
                p.staticKeyword || has(p.modifiers, syntax::SyntaxKind::StaticKeyword) ||
                has(p.modifiers, syntax::SyntaxKind::OverrideKeyword) ||
                !has(p.modifiers, syntax::SyntaxKind::PublicKeyword) || !supportedType) continue;
            props.insert(p.identifierToken.text);
        }
    }
    PropertyContext out{Utf8(rel), {}};
    for (const auto& name : props) { if (!out.stringProps.empty()) out.stringProps += '|'; out.stringProps += name; }
    return out;
}

inline bool ExposePropertyInScript(
    const std::filesystem::path& project,
    const aero::XamlDomDocument& dom,
    std::int32_t selected,
    std::string_view propName,
    std::string_view propType,
    std::string_view defaultVal,
    std::string* outError = nullptr) {
    if (!Ident(propName)) {
        if (outError) *outError = "Property name must be a valid identifier.";
        return false;
    }
    const bool okType = propType == "string" || propType == "int" || propType == "float" ||
        propType == "double" || propType == "bool" || propType == "Visibility";
    if (!okType) {
        if (outError) *outError = "Unsupported property type.";
        return false;
    }
    const auto ctx = GetPropertyContext(project, dom, selected);
    if (ctx.scriptRel.empty()) {
        if (outError) *outError = "No paired component .rs script found.";
        return false;
    }
    const auto fullPath = project / ctx.scriptRel;
    std::string text = ReadBounded(fullPath);
    if (text.empty()) return false;
    if (text.find(" " + std::string(propName) + " ") != std::string::npos ||
        text.find(" " + std::string(propName) + "{") != std::string::npos) {
        if (outError) *outError = "Property already exists in component script.";
        return false;
    }
    const std::size_t closeBrace = text.rfind('}');
    if (closeBrace == std::string::npos) return false;
    std::string lit(defaultVal);
    if (propType == "string") {
        std::string esc;
        for (char c : defaultVal) {
            if (c == '"' || c == '\\') esc.push_back('\\');
            esc.push_back(c);
        }
        lit = "\"" + esc + "\"";
    } else if (propType == "Visibility") {
        if (lit == "Collapsed" || lit == "Visibility.Collapsed") lit = "Visibility.Collapsed";
        else if (lit == "Hidden" || lit == "Visibility.Hidden") lit = "Visibility.Hidden";
        else lit = "Visibility.Visible";
    } else if (lit.empty()) {
        lit = (propType == "bool") ? "false" : (propType == "float" ? "0.0f" : (propType == "double" ? "0.0" : "0"));
    } else if (propType == "float" && lit.back() != 'f' && lit.back() != 'F') {
        lit.push_back('f');
    }
    const std::string decl = "    public " + std::string(propType) + " " + std::string(propName) +
        " { get; set; } = " + lit + ";\n";
    text.insert(closeBrace, decl);
    std::ofstream ofs(fullPath, std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    return static_cast<bool>(ofs);
}

} // namespace aero_studio::xaml_components
