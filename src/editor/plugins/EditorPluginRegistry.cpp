#include "aero_studio/plugins/EditorPluginRegistry.hpp"

#include "aero_engine/runtime/EngineWorld.hpp"

#include <algorithm>
#include <cstdio>

namespace aero_studio {

namespace {

thread_local std::vector<std::string>* gActivePluginLogSink = nullptr;

struct ScopedPluginLogSink {
    std::vector<std::string>* prev = nullptr;
    explicit ScopedPluginLogSink(std::vector<std::string>* sink) noexcept : prev(gActivePluginLogSink) {
        gActivePluginLogSink = sink;
    }
    ~ScopedPluginLogSink() noexcept {
        gActivePluginLogSink = prev;
    }
};

[[nodiscard]] std::string StripAttributeTail(std::string_view rawName) {
    std::string_view s = rawName;
    if (const std::size_t sep = s.rfind("::"); sep != std::string_view::npos) {
        s = s.substr(sep + 2u);
    }
    if (const std::size_t dot = s.rfind('.'); dot != std::string_view::npos) {
        s = s.substr(dot + 1u);
    }
    constexpr std::string_view kSuffix = "Attribute";
    if (s.size() > kSuffix.size() &&
        s.compare(s.size() - kSuffix.size(), kSuffix.size(), kSuffix) == 0) {
        s = s.substr(0, s.size() - kSuffix.size());
    }
    return std::string(s);
}

[[nodiscard]] std::string ExtractAttrString(
    const realscript::game::ScriptAttribute& attr,
    std::initializer_list<const char*> preferredKeys,
    bool fallbackFirstString = true) {
    for (const char* key : preferredKeys) {
        const auto it = attr.arguments.find(key);
        if (it != attr.arguments.end()) {
            if (const auto* sp = std::get_if<std::string>(&it->second)) {
                return *sp;
            }
        }
    }
    if (fallbackFirstString) {
        for (const auto& [_, val] : attr.arguments) {
            if (const auto* sp = std::get_if<std::string>(&val)) {
                return *sp;
            }
        }
    }
    return {};
}

[[nodiscard]] std::int64_t ExtractAttrInt(
    const realscript::game::ScriptAttribute& attr,
    const char* key,
    std::int64_t defVal = 0) {
    const auto it = attr.arguments.find(key);
    if (it == attr.arguments.end()) return defVal;
    if (const auto* iv = std::get_if<std::int64_t>(&it->second)) return *iv;
    if (const auto* i32 = std::get_if<std::int32_t>(&it->second)) return static_cast<std::int64_t>(*i32);
    return defVal;
}

[[nodiscard]] std::string FormatPluginValue(
    const realscript::runtime::Value& val,
    const realscript::runtime::ManagedHeap* heap) {
    if (std::holds_alternative<std::monostate>(val)) return {};
    bool b = false;
    if (val.tryGetBool(b)) return b ? "true" : "false";
    std::int64_t i64 = 0;
    if (val.tryGetInt64(i64)) return std::to_string(i64);
    double d = 0.0;
    if (val.tryGetDouble(d)) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.6g", d);
        return std::string(buf);
    }
    if (const auto* sp = std::get_if<std::string>(&val)) return *sp;
    if (const auto* sv = std::get_if<realscript::runtime::StringValue>(&val)) return sv->str();
    if (const auto* ref = std::get_if<realscript::runtime::ObjectRef>(&val)) {
        if (ref->valid() && ref->kind == realscript::runtime::ObjectKind::String && heap) {
            if (const auto view = heap->stringView(*ref)) {
                return std::string(*view);
            }
        }
    }
    return {};
}

} // namespace

EditorPluginRegistry::EditorPluginRegistry(std::uint64_t defaultInstructionBudget)
    : instructionBudget_(defaultInstructionBudget > 0u ? defaultInstructionBudget : 100000u) {}

void EditorPluginRegistry::Clear() {
    runtime_.reset();
    program_ = {};
    ownedApi_.reset();
    customEditors_.clear();
    menuItems_.clear();
    editorPanes_.clear();
    logs_.clear();
}

bool EditorPluginRegistry::LoadFromProgram(
    const realscript::game::GameProgram& program,
    const realscript::game::ScriptMetadataRegistry& metadata,
    std::string* outError) {
    customEditors_.clear();
    menuItems_.clear();
    editorPanes_.clear();
    runtime_.reset();
    program_ = program;

    if (!program_.valid()) {
        if (outError) *outError = "Cannot load editor plugins: invalid GameProgram";
        return false;
    }

    runtime_ = std::make_unique<realscript::game::ScriptRuntime>(program_);

    const auto snap = metadata.snapshot();
    for (const auto& [typeName, attrs] : snap.typeAttributes) {
        for (const auto& attr : attrs) {
            const std::string normName = StripAttributeTail(attr.name);
            if (normName == "CustomEditor") {
                CustomEditorRegistration reg{};
                reg.canonicalTypeName = typeName;
                reg.targetTypeName = ExtractAttrString(attr, {"target", "targetType", "0", "arg0"}, true);
                const std::string methodOverride = ExtractAttrString(attr, {"method", "hook"}, false);
                if (!methodOverride.empty()) reg.inspectorMethodName = methodOverride;
                reg.xamlPath = ExtractAttrString(attr, {"xaml", "xamlPath"}, false);
                if (!reg.targetTypeName.empty()) {
                    customEditors_.push_back(std::move(reg));
                }
            } else if (normName == "EditorPane") {
                EditorPaneRegistration reg{};
                reg.canonicalTypeName = typeName;
                reg.paneId = ExtractAttrString(attr, {"id", "paneId", "0", "arg0"}, true);
                reg.title = ExtractAttrString(attr, {"title", "1", "arg1"}, false);
                if (reg.title.empty()) reg.title = reg.paneId;
                const std::string zone = ExtractAttrString(attr, {"zone", "defaultZone"}, false);
                if (!zone.empty()) reg.defaultZone = zone;
                reg.xamlPath = ExtractAttrString(attr, {"xaml", "xamlPath"}, false);
                if (!reg.paneId.empty()) {
                    editorPanes_.push_back(std::move(reg));
                }
            } else if (normName == "MenuItem") {
                MenuItemRegistration reg{};
                reg.canonicalTypeName = typeName;
                reg.menuPath = ExtractAttrString(attr, {"path", "menuPath", "0", "arg0"}, true);
                reg.methodName = ExtractAttrString(attr, {"method"}, false);
                if (reg.methodName.empty()) reg.methodName = "Execute";
                reg.shortcut = ExtractAttrString(attr, {"shortcut"}, false);
                reg.priority = ExtractAttrInt(attr, "priority", 0);
                if (!reg.menuPath.empty()) {
                    menuItems_.push_back(std::move(reg));
                }
            }
        }
    }

    for (const auto& memberMeta : snap.members) {
        for (const auto& attr : memberMeta.attributes) {
            const std::string normName = StripAttributeTail(attr.name);
            if (normName == "MenuItem") {
                MenuItemRegistration reg{};
                reg.canonicalTypeName = memberMeta.canonicalTypeName;
                reg.methodName = memberMeta.memberName;
                reg.menuPath = ExtractAttrString(attr, {"path", "menuPath", "0", "arg0"}, true);
                reg.shortcut = ExtractAttrString(attr, {"shortcut"}, false);
                reg.priority = ExtractAttrInt(attr, "priority", 0);
                if (!reg.menuPath.empty()) {
                    menuItems_.push_back(std::move(reg));
                }
            }
        }
    }

    std::sort(customEditors_.begin(), customEditors_.end(), [](const CustomEditorRegistration& a, const CustomEditorRegistration& b) {
        return a.targetTypeName < b.targetTypeName;
    });
    std::sort(menuItems_.begin(), menuItems_.end(), [](const MenuItemRegistration& a, const MenuItemRegistration& b) {
        if (a.priority != b.priority) return a.priority < b.priority;
        return a.menuPath < b.menuPath;
    });
    std::sort(editorPanes_.begin(), editorPanes_.end(), [](const EditorPaneRegistration& a, const EditorPaneRegistration& b) {
        return a.paneId < b.paneId;
    });
    return true;
}

bool EditorPluginRegistry::CompileAndLoadPlugins(
    const std::vector<realscript::compiler::SourceFile>& pluginSources,
    std::vector<std::string>* outDiagnostics) {
    if (outDiagnostics) outDiagnostics->clear();
    Clear();

    ownedApi_ = std::make_unique<realscript::game::GameApi>(
        realscript::game::createIsolatedHeap(),
        std::make_shared<realscript::runtime::NativeHandleRegistry>());
    aero_engine::RegisterEngineScriptBindings(*ownedApi_);
    ownedApi_->function("Aero.Editor", "Log", [](std::string msg) {
        if (gActivePluginLogSink) {
            gActivePluginLogSink->push_back(std::move(msg));
        }
    });

    realscript::game::GameScriptCompiler compiler(*ownedApi_);
    const auto compiled = compiler.compile(pluginSources);
    if (outDiagnostics) {
        for (const auto& d : compiled.diagnostics.items()) {
            outDiagnostics->push_back("[" + d.code + "] " + d.message);
        }
    }
    if (!compiled.succeeded()) {
        return false;
    }

    realscript::game::ScriptMetadataRegistry metadata;
    metadata.populateFromProgram(compiled.program);

    std::string loadErr;
    if (!LoadFromProgram(compiled.program, metadata, &loadErr)) {
        if (outDiagnostics && !loadErr.empty()) {
            outDiagnostics->push_back(loadErr);
        }
        return false;
    }
    return true;
}

const CustomEditorRegistration* EditorPluginRegistry::FindCustomEditorForTarget(
    std::string_view targetTypeName) const noexcept {
    for (const auto& reg : customEditors_) {
        if (reg.targetTypeName == targetTypeName) return &reg;
    }
    return nullptr;
}

const MenuItemRegistration* EditorPluginRegistry::FindMenuItem(
    std::string_view menuPath) const noexcept {
    for (const auto& reg : menuItems_) {
        if (reg.menuPath == menuPath) return &reg;
    }
    return nullptr;
}

const EditorPaneRegistration* EditorPluginRegistry::FindEditorPane(
    std::string_view paneId) const noexcept {
    for (const auto& reg : editorPanes_) {
        if (reg.paneId == paneId) return &reg;
    }
    return nullptr;
}

PluginExecutionResult EditorPluginRegistry::InvokePluginMethodSandboxed(
    const std::string& canonicalTypeName,
    const std::string& methodName,
    const std::vector<realscript::runtime::Value>& args,
    std::uint64_t budget) {
    PluginExecutionResult res{};
    if (!runtime_) {
        res.error = "EditorPluginRegistry has no loaded plugin runtime";
        return res;
    }

    const auto typeOpt = runtime_->findType(canonicalTypeName);
    if (!typeOpt.has_value()) {
        res.error = "Plugin type not found: " + canonicalTypeName;
        return res;
    }

    const auto methodOpt = runtime_->findMethod(*typeOpt, methodName, args.size());
    if (!methodOpt.has_value()) {
        res.error = "Plugin method not found: " + canonicalTypeName + "::" + methodName +
                    " (arity " + std::to_string(args.size()) + ")";
        return res;
    }

    realscript::runtime::ExecutionOptions opts{};
    opts.limits.instructionBudget = budget > 0u ? budget : instructionBudget_;

    std::vector<std::string> callLogs;
    ScopedPluginLogSink logScope(&callLogs);

    realscript::runtime::ExecutionResult execRes{};
    if (!methodOpt->instance()) {
        execRes = runtime_->invokeStatic(*methodOpt, args, opts);
    } else {
        realscript::runtime::RuntimeError ctorErr{};
        auto instance = runtime_->createObject(*typeOpt, {}, ctorErr, opts);
        if (!instance.has_value()) {
            res.error = "Failed to instantiate plugin " + canonicalTypeName + ": " + ctorErr.message;
            res.budgetExceeded = (ctorErr.code == realscript::runtime::ErrorCode::InstructionBudgetExceeded);
            res.logs = callLogs;
            logs_.insert(logs_.end(), callLogs.begin(), callLogs.end());
            return res;
        }
        execRes = runtime_->invoke(*instance, *methodOpt, args, opts);
    }

    res.logs = callLogs;
    logs_.insert(logs_.end(), callLogs.begin(), callLogs.end());

    if (!execRes.succeeded) {
        res.error = execRes.error.message;
        res.budgetExceeded = (execRes.error.code == realscript::runtime::ErrorCode::InstructionBudgetExceeded);
        return res;
    }

    res.returnValueText = FormatPluginValue(execRes.value, runtime_->heap().get());
    res.succeeded = true;
    return res;
}

PluginExecutionResult EditorPluginRegistry::ExecuteMenuItem(
    std::string_view menuPath,
    std::optional<std::uint64_t> overrideBudget) {
    const MenuItemRegistration* item = FindMenuItem(menuPath);
    if (!item) {
        PluginExecutionResult res{};
        res.error = "MenuItem not registered: " + std::string(menuPath);
        return res;
    }
    return InvokePluginMethodSandboxed(
        item->canonicalTypeName,
        item->methodName,
        {},
        overrideBudget.value_or(instructionBudget_));
}

PluginExecutionResult EditorPluginRegistry::InvokeCustomEditorHook(
    std::string_view targetTypeName,
    const std::string& hookMethodName,
    const std::vector<realscript::runtime::Value>& args,
    std::optional<std::uint64_t> overrideBudget) {
    const CustomEditorRegistration* editor = FindCustomEditorForTarget(targetTypeName);
    if (!editor) {
        PluginExecutionResult res{};
        res.error = "No CustomEditor registered for target: " + std::string(targetTypeName);
        return res;
    }
    const std::string method = hookMethodName.empty() ? editor->inspectorMethodName : hookMethodName;
    return InvokePluginMethodSandboxed(
        editor->canonicalTypeName,
        method,
        args,
        overrideBudget.value_or(instructionBudget_));
}

PluginExecutionResult EditorPluginRegistry::InvokeEditorPaneHook(
    std::string_view paneId,
    const std::string& hookMethodName,
    const std::vector<realscript::runtime::Value>& args,
    std::optional<std::uint64_t> overrideBudget) {
    const EditorPaneRegistration* pane = FindEditorPane(paneId);
    if (!pane) {
        PluginExecutionResult res{};
        res.error = "No EditorPane registered with id: " + std::string(paneId);
        return res;
    }
    return InvokePluginMethodSandboxed(
        pane->canonicalTypeName,
        hookMethodName,
        args,
        overrideBudget.value_or(instructionBudget_));
}

} // namespace aero_studio
