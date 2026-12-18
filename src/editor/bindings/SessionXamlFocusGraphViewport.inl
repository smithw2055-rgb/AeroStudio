// Included inside aero_studio. Read-only sandbox observations, not an
// input route and not persisted in the authoring model.
void StudioWorkbenchSession::SyncXamlFocusGraphToUi(bool inlinePreview, bool force) {
    const std::size_t slot = inlinePreview ? 0u : 1u;
    auto& last = lastXamlFocusGraph_[slot];
    if (!force && !xamlFocusGraphOn_ && !last.world) return;
    const bool local = xamlFocusGraphOn_ && uiPreviewRunner_ && (inlinePreview ? xamlInlinePreviewActive_ :
        !xamlInlinePreviewActive_ && !HasExternalRuntimeConnected() && &ActiveRuntimeBridge() == uiPreviewRunner_.get());
    const auto world = local ? uiPreviewRunner_->LiveXamlWorldId() : 0u;
    if (!force && world == last.world && (!world || frameCounter_ % 3u != 0u)) return;
    auto graph = world ? uiPreviewRunner_->SnapshotXamlFocusGraph() : bridge::LiveXamlFocusGraph{};
    if (!force && graph.world == last.world && graph.nodes == last.nodes && graph.links == last.links &&
        graph.current == last.current && graph.directions == last.directions && graph.limited == last.limited) return;
    const auto root = appHost_.RootScriptObject();
    if (!root.valid()) return;
    const auto sv = [](std::string_view text) -> aero::UnifiedValue { return aero::StringValue{text}; };
    const auto token = graph.world ? std::to_string(graph.world) : std::string{};
    if (appHost_.InvokeScriptMethod(root, "HostSetXamlFocusGraph", {
            aero::UnifiedValue{inlinePreview}, sv(token), sv(graph.nodes), sv(graph.links), sv(graph.current),
            sv(graph.directions), aero::UnifiedValue{graph.limited}})) last = std::move(graph);
}
