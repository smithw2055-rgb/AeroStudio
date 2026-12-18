// Snapshot the live router and wired targets. Never simulate navigation here:
// app callbacks may consume input, and inferred fallback isn't a stable edge.
LiveXamlFocusGraph StandaloneUiPreviewRunner::SnapshotXamlFocusGraph() const {
    LiveXamlFocusGraph graph;
    graph.world = LiveXamlWorldId();
    if (!graph.world) return graph;
    const auto& sandbox = *sandboxHost_;
    const auto& world = sandbox.World();
    const auto focused = sandbox.InputRouter().FocusedNode();
    const float vw = static_cast<float>(sandbox.Config().viewportWidth);
    const float vh = static_cast<float>(sandbox.Config().viewportHeight);
    if (!(vw > 0.0f && vh > 0.0f)) return graph;
    using Query = aero::VisualLayoutRectQuery;
    using Direction = aero::FocusDirection;
    constexpr std::array<Direction, 4> dirs{Direction::Left, Direction::Right, Direction::Up, Direction::Down};
    constexpr std::size_t maxTargets = 80u;
    constexpr std::size_t maxVisited = 2048u;
    using Rect = std::array<float, 4>;
    const auto rect = [&](aero::VisualNodeId id) -> std::optional<Rect> {
        const float x = world.GetLayoutRectScalar(id, Query::ViewportX);
        const float y = world.GetLayoutRectScalar(id, Query::ViewportY);
        const float w = world.GetLayoutRectScalar(id, Query::ViewportWidth);
        const float h = world.GetLayoutRectScalar(id, Query::ViewportHeight);
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h) ||
            w <= 0.0f || h <= 0.0f || x + w <= 0.0f || y + h <= 0.0f || x >= vw || y >= vh ||
            std::max({std::abs(x), w}) > vw * 4.0f || std::max({std::abs(y), h}) > vh * 4.0f)
            return std::nullopt;
        return Rect{x / vw, y / vh, w / vw, h / vh};
    };
    const auto writeCoords = [](std::string& dest, const auto& values) {
        for (const auto value : values) {
            char decimal[32];
            const auto out = std::to_chars(decimal, decimal + sizeof(decimal), value, std::chars_format::fixed, 5);
            if (!dest.empty()) dest += ',';
            if (out.ec == std::errc{}) dest.append(decimal, out.ptr);
            else dest += '0';
        }
    };
    const auto runtimeKey = [](aero::VisualNodeId id) {
        return std::to_string(id.index) + ":" + std::to_string(id.generation);
    };
    const auto focusable = [](const aero::VisualNode* node) {
        return node && node->layout.visibility == aero::Visibility::Visible &&
            node->layout.isEnabled && node->layout.isFocusable;
    };
    const auto originFor = [&](aero::VisualNodeId id, const aero::VisualNode& node) -> const LiveXamlOrigin* {
        const auto it = std::lower_bound(liveXamlOrigins_.begin(), liveXamlOrigins_.end(), LiveXamlInstanceKey(id),
            [](const LiveXamlOrigin& origin, std::uint64_t key) { return LiveXamlInstanceKey(origin.id) < key; });
        return it != liveXamlOrigins_.end() && it->id == id && it->owner == node.scriptOwner ? &*it : nullptr;
    };
    const auto appendTarget = [&](aero::VisualNodeId id, const aero::VisualNode& node) {
        const std::optional<Rect> r = rect(id);
        if (!r) return false;
        writeCoords(graph.nodes, *r);
        graph.nodes += id == focused ? ",1," : ",0,";
        graph.nodes += runtimeKey(id);
        graph.nodes += ',';
        int metadata = 0;
        const auto* origin = originFor(id, node);
        const auto tab = origin ? std::string_view{origin->tabIndex} : std::string_view{};
        bool literal = false;
        if (!tab.empty()) {
            const auto parsed = std::from_chars(tab.data(), tab.data() + tab.size(), metadata);
            literal = parsed.ec == std::errc{} && parsed.ptr == tab.data() + tab.size();
        }
        graph.nodes += literal ? std::to_string(metadata) : (tab.empty() ? "-" : "?");
        for (const auto dir : dirs) {
            const auto target = world.GetXYFocusTarget(id, dir);
            if (!focusable(world.GetNode(target))) continue;
            const std::optional<Rect> t = rect(target);
            if (!t) continue;
            // Only draw actual wired, currently eligible targets. The engine
            // can still route differently if an application consumes input.
            writeCoords(graph.links, Rect{(*r)[0] + (*r)[2] * 0.5f, (*r)[1] + (*r)[3] * 0.5f,
                                          (*t)[0] + (*t)[2] * 0.5f, (*t)[1] + (*t)[3] * 0.5f});
            graph.links += id == focused ? ",1" : ",0";
        }
        return true;
    };

    std::vector<aero::VisualNodeId> pending{world.Root()};
    const auto* focusedNode = world.GetNode(focused);
    std::size_t shown = focusedNode && appendTarget(focused, *focusedNode) ? 1u : 0u;
    for (std::size_t i = 0; i < pending.size() && shown < maxTargets; ++i) {
        const auto id = pending[i];
        const auto* node = world.GetNode(id);
        if (!node || node->layout.visibility != aero::Visibility::Visible || !node->layout.isEnabled) continue;
        if (id != focused && node->layout.isFocusable && appendTarget(id, *node)) ++shown;
        for (const auto child : node->children) {
            if (pending.size() == maxVisited) { graph.limited = true; break; }
            pending.push_back(child);
        }
        if (shown == maxTargets && i + 1u < pending.size()) graph.limited = true;
    }

    if (!focusedNode) return graph;
    const auto identity = [&](aero::VisualNodeId id, const aero::VisualNode& node) {
        auto label = ReadNativeXamlName(sandbox, node);
        if (label.size() > 64u) label.clear();
        return (label.empty() ? "" : "#" + label + " ") + "[" + runtimeKey(id) + "]";
    };
    graph.current = identity(focused, *focusedNode);
    const auto* origin = originFor(focused, *focusedNode);
    if (origin) {
        const auto file = std::filesystem::u8path(mountedXamlPath_).filename().u8string();
        graph.current += "  " + std::string(file.begin(), file.end()) + ":" +
            std::to_string(origin->line) + ":" + std::to_string(origin->column);
        if (!origin->tabIndex.empty()) graph.current += "  TabIndex=" + origin->tabIndex;
    }
    for (std::size_t i = 0; i < dirs.size(); ++i) {
        const auto target = world.GetXYFocusTarget(focused, dirs[i]);
        if (i > 0) graph.directions += '\n';
        if (const auto* node = world.GetNode(target)) {
            graph.directions += focusable(node) ? 'R' : 'B';
            graph.directions += identity(target, *node);
        } else {
            graph.directions += origin && origin->authoredXYFocus[i] ? 'A' : '-';
        }
    }
    return graph;
}
