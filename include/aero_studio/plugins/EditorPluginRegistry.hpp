#pragma once

#include "realscript/game/GameBindings.h"
#include "realscript/game/GameScriptCompiler.h"
#include "realscript/game/GameScripting.h"
#include "realscript/game/GameplayMetadata.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

struct CustomEditorRegistration {
    std::string canonicalTypeName;
    std::string targetTypeName;
    std::string inspectorMethodName = "OnInspectorGui";
    std::string xamlPath;
};

struct MenuItemRegistration {
    std::string menuPath;
    std::string canonicalTypeName;
    std::string methodName;
    std::string shortcut;
    std::int64_t priority = 0;
};

struct EditorPaneRegistration {
    std::string paneId;
    std::string title;
    std::string canonicalTypeName;
    std::string defaultZone = "Right";
    std::string xamlPath;
};

struct PluginExecutionResult {
    bool succeeded = false;
    bool budgetExceeded = false;
    std::string returnValueText;
    std::string error;
    std::vector<std::string> logs;
};

// Phase 9.3: Self-Hosted RealScript + XAML Editor Plugin Registry with Strict Instruction-Budget Sandboxing
class EditorPluginRegistry {
public:
    explicit EditorPluginRegistry(std::uint64_t defaultInstructionBudget = 100000u);

    void SetInstructionBudget(std::uint64_t budget) noexcept { instructionBudget_ = budget; }
    [[nodiscard]] std::uint64_t InstructionBudget() const noexcept { return instructionBudget_; }

    // Scans ScriptMetadataRegistry for [CustomEditor(target=...)], [MenuItem(path=...)], [EditorPane(id=..., title=...)]
    bool LoadFromProgram(
        const realscript::game::GameProgram& program,
        const realscript::game::ScriptMetadataRegistry& metadata,
        std::string* outError = nullptr);

    // Compiles plugin .rs sources in an isolated plugin sandbox and scans their attributes
    bool CompileAndLoadPlugins(
        const std::vector<realscript::compiler::SourceFile>& pluginSources,
        std::vector<std::string>* outDiagnostics = nullptr);

    void Clear();

    [[nodiscard]] const std::vector<CustomEditorRegistration>& CustomEditors() const noexcept { return customEditors_; }
    [[nodiscard]] const std::vector<MenuItemRegistration>& MenuItems() const noexcept { return menuItems_; }
    [[nodiscard]] const std::vector<EditorPaneRegistration>& EditorPanes() const noexcept { return editorPanes_; }

    [[nodiscard]] const CustomEditorRegistration* FindCustomEditorForTarget(std::string_view targetTypeName) const noexcept;
    [[nodiscard]] const MenuItemRegistration* FindMenuItem(std::string_view menuPath) const noexcept;
    [[nodiscard]] const EditorPaneRegistration* FindEditorPane(std::string_view paneId) const noexcept;

    // Sandboxed execution of registered plugin callbacks (never hangs editor on infinite loops!)
    PluginExecutionResult ExecuteMenuItem(
        std::string_view menuPath,
        std::optional<std::uint64_t> overrideBudget = std::nullopt);

    PluginExecutionResult InvokeCustomEditorHook(
        std::string_view targetTypeName,
        const std::string& hookMethodName = "OnInspectorGui",
        const std::vector<realscript::runtime::Value>& args = {},
        std::optional<std::uint64_t> overrideBudget = std::nullopt);

    PluginExecutionResult InvokeEditorPaneHook(
        std::string_view paneId,
        const std::string& hookMethodName = "OnPaneOpen",
        const std::vector<realscript::runtime::Value>& args = {},
        std::optional<std::uint64_t> overrideBudget = std::nullopt);

    [[nodiscard]] const std::vector<std::string>& CapturedLogs() const noexcept { return logs_; }
    void ClearLogs() noexcept { logs_.clear(); }

private:
    PluginExecutionResult InvokePluginMethodSandboxed(
        const std::string& canonicalTypeName,
        const std::string& methodName,
        const std::vector<realscript::runtime::Value>& args,
        std::uint64_t budget);

    std::uint64_t instructionBudget_ = 100000u;
    std::unique_ptr<realscript::game::GameApi> ownedApi_;
    realscript::game::GameProgram program_;
    std::unique_ptr<realscript::game::ScriptRuntime> runtime_;

    std::vector<CustomEditorRegistration> customEditors_;
    std::vector<MenuItemRegistration> menuItems_;
    std::vector<EditorPaneRegistration> editorPanes_;
    std::vector<std::string> logs_;
};

} // namespace aero_studio
