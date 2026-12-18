// Included inside aero_studio::bridge. Inspect the same native hit-test/tree
// used for normal sandbox input; do not send an application pointer event.
aero::Point StandaloneUiPreviewRunner::SandboxPointer(float normX, float normY) const noexcept {
    const auto& cfg = sandboxHost_->Config();
    return {std::clamp(normX, 0.0f, 1.0f) * static_cast<float>(std::max(cfg.viewportWidth, 1u)),
            std::clamp(normY, 0.0f, 1.0f) * static_cast<float>(std::max(cfg.viewportHeight, 1u))};
}

std::uint64_t StandaloneUiPreviewRunner::LiveXamlWorldId() const noexcept {
    return state_ != RuntimeSessionState::Stopped && sandboxHost_ && !IsSandboxFrameSuspended()
        ? sandboxHost_->World().WorldInstanceId() : 0u;
}

namespace {
std::string ReadNativeXamlName(const aero::AeroAppHost& host, const aero::VisualNode& node) {
    aero::UnifiedValue name;
    // Read the UIElement field, not a user-overridable method.
    if (!node.hasScriptOwner || !host.ReadScriptMember(node.scriptOwner, "_name", name)) return {};
    if (const auto* value = std::get_if<aero::StringValue>(&name)) return value->str();
    if (const auto* value = std::get_if<std::string>(&name)) return *value;
    if (const auto* value = std::get_if<aero::ObjectRef>(&name)) {
        if (const auto s = host.Domains().stringViewAcrossDomains(*value)) return std::string(*s);
    }
    return {};
}

const char* LiveXamlKind(aero::VisualKind kind) noexcept {
    switch (kind) {
        case aero::VisualKind::Text: return "Text";
        case aero::VisualKind::Image: return "Image";
        case aero::VisualKind::Vector: return "Vector";
        case aero::VisualKind::CanvasDraw: return "Custom Draw";
        default: return "Box";
    }
}

std::uint64_t LiveXamlInstanceKey(aero::VisualNodeId id) {
    return (static_cast<std::uint64_t>(id.generation) << 32u) | id.index;
}

bool NamedDirectXamlElement(const aero::XamlDomDocument& dom, const aero::XamlDomElement& element) {
    for (auto* cursor = &element; cursor; cursor = dom.GetElement(cursor->parentId)) {
        const auto& tag = cursor->localName;
        if (tag == "ControlTemplate" || tag == "DataTemplate" || tag == "ItemsPanelTemplate" ||
            tag == "ResourceDictionary" || tag == "Style" || tag.find('.') != std::string::npos) return false;
    }
    return true;
}
} // namespace

void StandaloneUiPreviewRunner::IndexMountedXamlSource() {
    liveXamlOrigins_.clear();
    aero::XamlDomDocument dom;
    if (mountedXamlText_.empty() || !aero::XamlDomDocument::Parse(mountedXamlText_, dom)) return;
    const auto* sourceRoot = dom.GetElement(dom.RootElementId());
    const auto rootObject = sandboxHost_->RootScriptObject();
    if (!sourceRoot || !rootObject.valid()) return;
    const auto& visualWorld = sandboxHost_->World();
    auto record = [&](aero::ObjectRef owner, const aero::XamlDomElement& source) {
        aero::UnifiedValue handle;
        aero::NativeHandle native{};
        if (!sandboxHost_->ReadScriptMember(owner, "__nativeHandle", handle) ||
            !handle.tryGetNativeHandle(native)) return;
        const auto id = visualWorld.ResolveHandle(native);
        const auto* node = visualWorld.GetNode(id);
        if (!node || node->scriptOwner != owner) return;
        LiveXamlOrigin origin{id, owner, source.openTagSpan.startLine, source.openTagSpan.startColumn, {}, {}};
        for (const auto key : {"TabIndex", "KeyboardNavigation.TabIndex"}) {
            if (const auto value = dom.GetAttributeValue(source.id, key)) {
                origin.tabIndex = value->size() <= 30u ? std::string(*value) : "...";
                break;
            }
        }
        constexpr std::array<std::string_view, 4> xy{
            "XYFocusLeft", "XYFocusRight", "XYFocusUp", "XYFocusDown"};
        for (std::size_t i = 0; i < xy.size(); ++i) {
            origin.authoredXYFocus[i] = dom.FindAttribute(source.id, xy[i]) != nullptr;
            // Property elements count as authored too, but no source-name
            // heuristic is used to attach a runtime target to either spelling.
            for (const auto childId : source.children) {
                const auto* child = dom.GetElement(childId);
                if (!child) continue;
                const auto name = std::string_view{child->localName};
                const auto dot = name.rfind('.');
                if (dot != std::string_view::npos && name.substr(dot + 1u) == xy[i])
                    origin.authoredXYFocus[i] = true;
            }
        }
        liveXamlOrigins_.push_back(std::move(origin));
    };
    const bool classed = dom.FindAttribute(sourceRoot->id, "x:Class") != nullptr;
    if (sourceRoot->localName == "Window" || (sourceRoot->localName == "UserControl" && classed)) {
        record(rootObject, *sourceRoot);
    }
    if (!classed) return; // A synthetic wrapper has no generated authored fields.
    std::unordered_map<std::string_view, int> counts;
    const auto authoredName = [&](std::int32_t id) {
        return dom.GetAttributeValue(id, "x:Name").value_or(dom.GetAttributeValue(id, "Name").value_or(""));
    };
    for (const auto& source : dom.Elements()) {
        if (const auto name = authoredName(source.id); !name.empty()) ++counts[name];
    }
    for (const auto& source : dom.Elements()) {
        if (source.id == dom.RootElementId() || !NamedDirectXamlElement(dom, source)) continue;
        const auto name = authoredName(source.id);
        if (name.empty() || counts[name] != 1 ||
            name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") != std::string_view::npos) continue;
        aero::UnifiedValue member;
        if (!sandboxHost_->ReadScriptMember(rootObject, name, member)) continue;
        const auto* value = std::get_if<aero::ObjectRef>(&member);
        if (!value || !value->valid() || *value == rootObject) continue;
        // Resolve the generated object field, then verify the native owner.
        // Do not fall back to name lookup, which crosses template instances.
        record(*value, source);
    }
    std::sort(liveXamlOrigins_.begin(), liveXamlOrigins_.end(),
        [](const LiveXamlOrigin& a, const LiveXamlOrigin& b) {
            return LiveXamlInstanceKey(a.id) < LiveXamlInstanceKey(b.id);
        });
}

std::optional<LiveXamlVisualNode> StandaloneUiPreviewRunner::InspectLiveXaml(
    std::uint64_t world, aero::VisualNodeId id) const {
    if (!world || world != LiveXamlWorldId()) return std::nullopt;
    const auto& nativeWorld = sandboxHost_->World();
    const auto* node = nativeWorld.GetNode(id);
    if (!node) return std::nullopt;
    LiveXamlVisualNode result;
    result.id = id;
    result.name = ReadNativeXamlName(*sandboxHost_, *node);
    result.kind = LiveXamlKind(node->kind);
    result.hitTestVisible = node->layout.isHitTestVisible;
    result.width = node->layout.layoutRect.width;
    result.height = node->layout.layoutRect.height;
    {
        std::string summary = "Op=" + std::to_string(static_cast<int>(std::lround(node->layout.opacity * 100.0f))) + "%";
        if (!node->layout.isEnabled) summary += " | Disabled";
        if (node->layout.isFocusable) summary += " | Focusable";
        if (node->layout.effectiveRtl) summary += " | RTL";
        if (node->layout.hasPerspective3D) summary += " | 3D";
        if (node->HasTextData() && !node->Text().text.empty()) {
            std::string txt = node->Text().text;
            if (txt.size() > 28u) txt = txt.substr(0u, 28u) + "...";
            summary += " | Text=\"" + txt + "\"";
        }
        result.runtimeSummary = std::move(summary);
    }
    for (const auto& origin : liveXamlOrigins_) {
        if (origin.id == id && origin.owner == node->scriptOwner) {
            result.sourceLine = origin.line;
            result.sourceColumn = origin.column;
            break;
        }
    }
    return result;
}

std::vector<LiveXamlVisualNode> StandaloneUiPreviewRunner::SnapshotLiveXaml(std::size_t limit) const {
    std::vector<LiveXamlVisualNode> rows;
    const auto worldId = LiveXamlWorldId();
    if (!worldId || !limit) return rows;
    const auto& world = sandboxHost_->World();
    std::vector<std::pair<aero::VisualNodeId, int>> pending{{world.Root(), 0}};
    while (!pending.empty() && rows.size() < limit) {
        const auto [id, depth] = pending.back();
        pending.pop_back();
        const auto* node = world.GetNode(id);
        if (!node) continue;
        if (auto row = InspectLiveXaml(worldId, id)) {
            row->depth = depth;
            rows.push_back(std::move(*row));
        }
        for (auto it = node->children.rbegin(); it != node->children.rend(); ++it)
            pending.emplace_back(*it, depth + 1);
    }
    return rows;
}

#include "StandaloneXamlFocusGraph.inl"

std::optional<LiveXamlVisualNode> StandaloneUiPreviewRunner::PickLiveXaml(
    std::uint64_t world, float normX, float normY) {
    if (!world || world != LiveXamlWorldId() || !std::isfinite(normX) || !std::isfinite(normY) ||
        normX < 0.0f || normX >= 1.0f || normY < 0.0f || normY >= 1.0f) return std::nullopt;
    const auto hit = sandboxHost_->InputRouter().HitTest(SandboxPointer(normX, normY));
    return InspectLiveXaml(world, hit);
}
