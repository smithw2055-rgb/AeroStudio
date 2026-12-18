#pragma once

#include "aero/compiler/XamlDom.hpp"
#include "aero/compiler/XamlSchemaDef.hpp"
#include "aero_studio/editors/XamlTemplateAndResourceService.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace aero_studio {

enum class XamlDiagnosticSeverity : std::uint8_t {
    Info = 0,
    Warning = 1,
    Error = 2,
};

struct XamlDiagnostic {
    int line1Based = 1;
    int col1Based = 1;
    int length = 1;
    XamlDiagnosticSeverity severity = XamlDiagnosticSeverity::Error;
    std::string message;
    std::string code;
};

struct XamlCompletionItem {
    std::string label;
    std::string insertText;
    std::string detail;
    std::string kind; // "Tag", "Property", "AttachedProperty", "Event", "Enum", "MarkupExtension", "Resource", "Binding"
};

struct XamlHoverResult {
    std::string title;
    std::string detail;
    std::string markdown;
    int line1Based = 1;
    int col1Based = 1;
};

struct XamlDefinitionLocation {
    std::string filePath;
    int line1Based = 1;
    int col1Based = 1;
    std::string symbolName;
};

struct XamlReflectedProperty {
    std::string name;
    std::string kindStr; // "Float", "Int", "Bool", "String", "Brush", "Thickness", "CornerRadius", "Point", "Enum", "Object"
    std::string typeName;
    std::string enumOptionsCsv;
    bool writable = true;
    bool inspectorVisible = true;
    int defaultBindingMode = 0; // 0 = OneWay, 1 = TwoWay
};

struct XamlReflectedTypeSchema {
    std::string tagName;
    std::string baseChain;
    std::string contentProperty;
    std::vector<XamlReflectedProperty> properties;
    std::vector<std::string> events;
};

struct XamlScriptSourceRef {
    std::string filePath;
    std::string content;
};

class XamlLanguageService {
public:
    XamlLanguageService();

    // Rebuilds semantic schema from AeroGUI2 stdlib (.rs), Aero.UI.Workbench (.rs), and optional project scripts.
    void RebuildSchema(
        const std::filesystem::path& stdlibDir = {},
        const std::filesystem::path& studioRootDir = {},
        const std::filesystem::path& projectRootDir = {},
        const std::vector<XamlScriptSourceRef>& extraScripts = {});

    void IngestProjectScripts(const std::vector<XamlScriptSourceRef>& scripts);
    void IngestProjectScriptsMap(const std::unordered_map<std::string, std::string>& scriptBuffersByPath);
    void IngestRawScriptSource(std::string_view rsContent);
    void FinalizeSchema();

    [[nodiscard]] const aero::XamlSemanticSchema& Schema() const noexcept { return schema_; }
    [[nodiscard]] const std::vector<std::string>& KnownTagNames() const noexcept { return knownTagNames_; }

    // 1. Context-aware XAML IntelliSense completions
    [[nodiscard]] std::vector<XamlCompletionItem> CompleteXamlAt(
        std::string_view xamlText,
        std::size_t line0Based,
        std::size_t col0Based,
        const std::vector<std::string>& resourceKeys = {},
        const std::vector<std::string>& bindingPaths = {}) const;

    // 2. Real-time XAML validation (XML syntax, unknown tags/attributes, unresolved StaticResource keys)
    [[nodiscard]] std::vector<XamlDiagnostic> ValidateXaml(
        std::string_view xamlText,
        const std::vector<std::string>& knownResourceKeys = {}) const;

    // 3. Rich hover documentation (type inheritance chain, property kind, default binding mode, resource preview)
    [[nodiscard]] std::optional<XamlHoverResult> HoverXamlAt(
        std::string_view xamlText,
        std::size_t line0Based,
        std::size_t col0Based) const;

    [[nodiscard]] std::optional<XamlHoverResult> HoverXamlAt(
        std::string_view xamlText,
        std::size_t line0Based,
        std::size_t col0Based,
        const XamlResourceGraphIndex& resourceIndex) const;

    // 4. Go-to-Definition (F12): resolves {StaticResource/DynamicResource} -> XAML file:line,
    //    or x:Class / routed event handler (e.g. Click="OnBoostClicked") -> RealScript .rs file:line!
    [[nodiscard]] std::optional<XamlDefinitionLocation> LocateDefinition(
        std::string_view xamlText,
        std::size_t line0Based,
        std::size_t col0Based,
        const XamlResourceGraphIndex& resourceIndex,
        const std::vector<XamlScriptSourceRef>& projectScripts,
        std::string_view currentXamlPath = {}) const;

    [[nodiscard]] std::optional<XamlDefinitionLocation> LocateDefinition(
        std::string_view xamlText,
        std::size_t line0Based,
        std::size_t col0Based,
        const std::vector<XamlResourceEntry>& resourceEntries,
        const std::vector<XamlScriptSourceRef>& projectScripts,
        std::string_view currentXamlPath = {}) const;

    [[nodiscard]] std::optional<XamlDefinitionLocation> LocateDefinition(
        std::string_view xamlText,
        std::size_t line0Based,
        std::size_t col0Based,
        const XamlResourceGraphIndex& resourceIndex,
        const std::unordered_map<std::string, std::string>& scriptBuffersByPath,
        std::string_view currentXamlPath = {}) const;

    // 5. Lossless-comment XAML Document Formatter (Shift+Alt+F)
    [[nodiscard]] std::string FormatXamlDocument(
        std::string_view xamlText,
        int indentSpaces = 4,
        int wrapAttrThreshold = 4) const;

    // 6. Inspector Schema Reflection (properties + enum CSVs + routed events)
    [[nodiscard]] XamlReflectedTypeSchema InspectTypeSchema(std::string_view tagName) const;

    // A missing value means this type has no editable Control.IsTabStop.
    [[nodiscard]] std::optional<bool> DefaultTabStop(std::string_view tagName) const;

    [[nodiscard]] static bool IsInspectorEditableProperty(
        std::string_view propName,
        std::string_view kindStr,
        std::string_view typeName) noexcept;

    [[nodiscard]] std::string GetEnumOptionsCsv(
        std::string_view targetType,
        std::string_view propName) const;

private:
    void IngestEnumMembersFromSource(std::string_view content);
    void IngestClassNamesFromSource(std::string_view content);
    void IngestReadOnlyPropsFromSource(std::string_view content);
    void SeedBuiltinEnumsAndTags();

    aero::XamlSemanticSchema schema_;
    std::unordered_map<std::string, std::vector<std::string>> enumMembersByType_;
    std::unordered_map<std::string, std::unordered_set<std::string>> readOnlyPropsByType_;
    std::unordered_set<std::string> discoveredTypes_;
    std::vector<std::string> knownTagNames_;
    std::filesystem::path cachedStdlibDir_;
    std::filesystem::path cachedStudioRootDir_;
};

} // namespace aero_studio
