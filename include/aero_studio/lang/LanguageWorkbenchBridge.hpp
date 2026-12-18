#pragma once

#include "aero/compiler/XamlDom.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/editors/XamlLanguageService.hpp"
#include "realscript/game/GameBindings.h"
#include "realscript/text/AssetGuid.h"
#include "realscript/tooling/LanguageService.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

// ============================================================================
// 1. Deterministic .agraph State Machine Graph -> .g.rs Compiler
// ============================================================================
struct StateNodeSpec {
    std::string id;
    std::string title;
    float x = 60.0f;
    float y = 60.0f;
    bool isInitial = false;
    std::string onEnterHook;
    std::string onTickHook;
};

struct StateTransitionSpec {
    std::string fromStateId;
    std::string toStateId;
    std::string triggerName;
};

struct StateGraphDocument {
    realscript::text::AssetGuid guid{};
    std::string moduleName = "Game.AI";
    std::string className = "GeneratedStateMachine";
    std::vector<StateNodeSpec> states;
    std::vector<StateTransitionSpec> transitions;

    [[nodiscard]] std::string SerializeToText() const;
    [[nodiscard]] bool ParseFromText(std::string_view text, std::string* outError = nullptr);
    [[nodiscard]] std::string EmitRealScriptCode() const;
};

// Domain 2: Behavior Tree (.agraph domain="bt") -> .g.rs
enum class BtNodeKind : std::uint8_t {
    Selector = 0,
    Sequence = 1,
    Condition = 2,
    Action = 3,
};

struct BehaviorTreeNodeSpec {
    std::string id;
    BtNodeKind kind = BtNodeKind::Sequence;
    std::string hookName; // Condition / Action method or key
    std::vector<std::string> childIds;
    float x = 40.0f;
    float y = 40.0f;
    std::string blackboardKey;
    float threshold = 0.5f;
};

struct BehaviorTreeDocument {
    realscript::text::AssetGuid guid{};
    std::string moduleName = "Game.AI";
    std::string className = "GeneratedBehaviorTree";
    std::string rootNodeId = "root";
    std::vector<BehaviorTreeNodeSpec> nodes;

    [[nodiscard]] std::string SerializeToText() const;
    [[nodiscard]] bool ParseFromText(std::string_view text, std::string* outError = nullptr);
    [[nodiscard]] std::string EmitRealScriptCode() const;
};

// Domain 3: PBR Material Shader Graph (.agraph domain="shader") -> GLSL 330 Fragment Shader
enum class ShaderNodeOp : std::uint8_t {
    UvCoord = 0,
    TimeScalar = 1,
    ColorConst = 2,
    FloatConst = 3,
    Multiply = 4,
    Add = 5,
    Lerp = 6,
    Fresnel = 7,
    PbrMaster = 8,
};

struct ShaderNodeSpec {
    std::string id;
    ShaderNodeOp op = ShaderNodeOp::ColorConst;
    float values[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    std::string inputA;
    std::string inputB;
    std::string inputT;
};

struct ShaderGraphDocument {
    realscript::text::AssetGuid guid{};
    std::string materialName = "CustomPbrSurface";
    std::vector<ShaderNodeSpec> nodes;

    [[nodiscard]] std::string SerializeToText() const;
    [[nodiscard]] bool ParseFromText(std::string_view text, std::string* outError = nullptr);
    [[nodiscard]] std::string EmitGlslFragmentShader() const;
};

// ============================================================================
// 2. Bidirectional Lossless XAML Split Designer Session
// ============================================================================
class XamlSplitDesignerSession {
public:
    explicit XamlSplitDesignerSession(EditorTransactionBus& transactionBus);

    // The workbench shares a designer across tabs. History must address the
    // original open buffer, not whichever DOM happens to be mounted at replay.
    using PatchTarget = std::function<bool(const std::string& expected, const std::string& replacement)>;
    void BindPatchTarget(std::string documentKey, PatchTarget target);
    bool ReplaceIfCurrent(const std::string& expected, const std::string& replacement);

    bool LoadSource(std::string xamlText, std::string* outError = nullptr);
    [[nodiscard]] const std::string& SourceText() const noexcept { return dom_.SourceText(); }
    [[nodiscard]] const aero::XamlDomDocument& Dom() const noexcept { return dom_; }

    // Code Editor Cursor -> Selected Visual Element Sync
    std::int32_t SyncSelectionFromCodeCursor(std::int32_t line1Based, std::int32_t col1Based) noexcept;
    void SetSelectedElementId(std::int32_t elementId) noexcept { selectedElementId_ = elementId; }
    [[nodiscard]] std::int32_t SelectedElementId() const noexcept { return selectedElementId_; }

    // Visual Canvas Inspector/Palette -> Surgical Undoable XAML Text Patch
    bool SetAttributeFromDesigner(
        std::int32_t elementId,
        std::string_view attrName,
        std::string_view newValue,
        std::string mergeKey = {});
    bool RemoveAttributeFromDesigner(
        std::int32_t elementId,
        std::string_view attrName,
        std::string mergeKey = {});
    bool InsertChildControlFromPalette(
        std::int32_t parentElementId,
        std::string_view childTagSnippet);
    bool InsertChildAtIndexFromDesigner(
        std::int32_t parentElementId,
        std::size_t childIndex,
        std::string_view childTagSnippet,
        std::string mergeKey = {});
    bool RemoveElementFromDesigner(
        std::int32_t elementId,
        std::string mergeKey = {});
    bool WrapElementsFromDesigner(
        const std::vector<std::int32_t>& elementIds,
        std::string_view wrapperTag,
        std::string_view wrapperAttributes = {},
        std::string mergeKey = {});
    bool ApplySourcePatchFromDesigner(
        const std::string& nextText,
        std::string description = "Edit XAML",
        std::string mergeKey = {});

private:
    bool CommitPatch(std::string description, std::string replacement, std::string mergeKey = {});
    std::string documentKey_;
    PatchTarget patchTarget_;

    EditorTransactionBus& transactionBus_;
    aero::XamlDomDocument dom_;
    std::int32_t selectedElementId_ = -1;
};

// ============================================================================
// 3. In-Process RealScript LanguageService Bridge (Diagnostics, Completion, Hover, Format)
// ============================================================================
class LanguageWorkbenchBridge {
public:
    LanguageWorkbenchBridge();

    void InjectEngineAmbientStubs(const realscript::game::GameApi& api);
    void InjectAmbientStubText(std::string_view stubSource);
    void SetUiStdlibRootDir(std::string_view stdlibRootDir);
    void SetUiStdlibDllPath(std::string_view stdlibDllPath);
    void SetStubCacheDir(std::string_view cacheDir);
    void SetXamlCodeBehindSources(const std::vector<realscript::compiler::SourceFile>& xamlFiles);
    void SyncProjectScriptSources(const std::vector<realscript::compiler::SourceFile>& scriptFiles);
    void ResetProjectSources();

    std::vector<realscript::tooling::LanguageDiagnostic> OpenOrUpdateDocument(
        const std::string& virtualOrAbsPath,
        const std::string& content);

    [[nodiscard]] std::vector<realscript::tooling::CompletionItem> CompleteAt(
        const std::string& path,
        std::size_t line0Based,
        std::size_t col0Based);

    [[nodiscard]] std::optional<realscript::tooling::HoverInfo> HoverAt(
        const std::string& path,
        std::size_t line0Based,
        std::size_t col0Based);

    [[nodiscard]] std::string FormatDocumentText(const std::string& path);

    [[nodiscard]] realscript::tooling::LanguageService& RawService() noexcept { return service_; }
    [[nodiscard]] XamlLanguageService& XamlService() noexcept { return xamlService_; }
    [[nodiscard]] const XamlLanguageService& XamlService() const noexcept { return xamlService_; }

private:
    void EnsureAmbientSourcesSynced(std::string_view activeContent);

    realscript::tooling::LanguageService service_;
    XamlLanguageService xamlService_;
    std::int64_t nextVersion_ = 1;
    std::string stdlibRootDir_;
    std::string stdlibDllPath_;
    std::string stubCacheDir_;
    bool useCustomStdlibRoot_ = false;
    bool uiPrecompiledAttached_ = false;
    bool stdlibLoaded_ = false;
    bool needUiStdlib_ = false;
    bool ambientDirty_ = false;
    std::vector<realscript::compiler::SourceFile> engineAmbientSources_;
    std::vector<realscript::compiler::SourceFile> stdlibAmbientSources_;
    std::vector<realscript::compiler::SourceFile> xamlGeneratedSources_;
    std::vector<std::string> syncedProjectDocPaths_;
};

} // namespace aero_studio
