
namespace {
bool CanReferenceNestedArtboard(const MotionDocumentBuilder& b,uint32_t owner,uint32_t source) {
    if (owner>=b.artboards.size() || source>=b.artboards.size() || owner==source) return false;
    std::vector<bool> seen(b.artboards.size(),false);
    std::vector<uint32_t> stack{source};
    while (!stack.empty()) {
        const auto current=stack.back();
        stack.pop_back();
        if (current==owner) return false;
        if (seen[current]) continue;
        seen[current]=true;
        const auto r=b.artboards[current].nodesRange;
        for (uint32_t j=0u;j<r.count && r.offset+j<b.nodes.size();++j) {
            const auto& node=b.nodes[r.offset+j];
            if (node.kind==MotionNodeKind::NestedArtboard && node.targetArtboardIdx<b.artboards.size())
                stack.push_back(node.targetArtboardIdx);
        }
    }
    return true;
}
bool CommitNestedAuthoring(motion_editor_session_t session,MotionDocumentBuilder builder,std::string& error) {
    std::vector<std::uint8_t> bytes;
    if (!builder.BuildAmobBytes(bytes,&error) || !session->CommitBytesToRuntime(bytes,true,&error)) return false;
    session->builder=std::move(builder);
    session->liveAmobBytes=std::move(bytes);
    return true;
}
}

motion_editor_result_t MotionEditor_AddNestedArtboard(motion_editor_session_t session,uint32_t artboard_idx,
    const char* name,uint32_t parent_local_idx,uint32_t* out_node_local_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE,"session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED,"no document loaded");
    if (session->inLiveDrag) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG,"finish the live edit first");
    auto b=session->builder;
    const auto active=session->artboardIdx;
    if (!CanReferenceNestedArtboard(b,active,artboard_idx))
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG,"nested artboard source is invalid or would create a cycle");
    const auto r=b.artboards[active].nodesRange;
    if (parent_local_idx==kMotionInvalidIndex && r.count!=0u) parent_local_idx=0u;
    if (parent_local_idx>=r.count)
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE,"parent is not on the current artboard");
    const auto parent=r.offset+parent_local_idx;
    MotionNodeDef placement{};
    placement.name=b.InternString(name && *name ? std::string_view(name) : std::string_view("Nested Artboard"));
    placement.kind=MotionNodeKind::NestedArtboard;
    placement.parentNodeIdx=parent;
    placement.targetArtboardIdx=artboard_idx;
    const auto global=InsertArtboardNode(b,active,placement);
    AppendU32IndexToRange(b,b.nodes[parent].childrenRange,global);
    auto& order=b.artboards[active].renderOrderRange;
    // Empty order means draw all artboard nodes naturally; preserve it.
    if (order.count!=0u) AppendU32IndexToRange(b,order,global);
    std::string error;
    if (!CommitNestedAuthoring(session,std::move(b),error))
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED,error);
    if (out_node_local_idx) *out_node_local_idx=global-r.offset;
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_SetNestedArtboard(motion_editor_session_t session,uint32_t node_local_idx,
    uint32_t artboard_idx,uint8_t driver_kind,uint32_t driver_index,float speed,bool playing) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE,"session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED,"no document loaded");
    if (session->inLiveDrag || driver_kind>2u || !std::isfinite(speed) || speed<0.01f || speed>64.0f)
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG,"invalid nested driver or speed (0.01 to 64)");
    auto b=session->builder;
    const auto active=session->artboardIdx;
    if (!CanReferenceNestedArtboard(b,active,artboard_idx))
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG,"nested artboard source is invalid or would create a cycle");
    const auto r=b.artboards[active].nodesRange;
    if (node_local_idx>=r.count || b.nodes[r.offset+node_local_idx].kind!=MotionNodeKind::NestedArtboard)
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE,"selected node is not a nested artboard");
    const auto& source=b.artboards[artboard_idx];
    if ((driver_kind==1u && driver_index>=source.stateMachinesRange.count) ||
        (driver_kind==2u && driver_index>=source.clipsRange.count))
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE,"driver does not belong to the source artboard");

    const auto node=r.offset+node_local_idx;
    b.nodes[node].targetArtboardIdx=artboard_idx;
    auto driver=kMotionInvalidIndex;
    const auto children=b.nodes[node].childrenRange;
    for (uint32_t j=0u;j<children.count && children.offset+j<b.u32Indices.size();++j) {
        const auto c=b.u32Indices[children.offset+j];
        if (c>=r.offset && c-r.offset<r.count && b.nodes[c].kind==MotionNodeKind::Group &&
            b.nodes[c].blendMode>=1u && b.nodes[c].blendMode<=4u) { driver=c; break; }
    }
    if (driver==kMotionInvalidIndex) {
        MotionNodeDef marker{};
        marker.name=b.InternString("Animation Driver");
        marker.kind=MotionNodeKind::Group;
        marker.parentNodeIdx=node;
        marker.sourceObjectId=kMotionInvalidIndex;
        driver=InsertArtboardNode(b,active,marker);
        AppendU32IndexToRange(b,b.nodes[node].childrenRange,driver);
    }
    auto& model=b.nodes[driver];
    model.blendMode=driver_kind==0u ? 4u : driver_kind;
    model.targetArtboardIdx=driver_kind==0u ? kMotionInvalidIndex : driver_index;
    model.x=speed;
    model.opacity=playing ? 1.0f : 0.0f;
    std::string error;
    if (!CommitNestedAuthoring(session,std::move(b),error))
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED,error);
    ClearErr();
    return MOTION_EDITOR_OK;
}
