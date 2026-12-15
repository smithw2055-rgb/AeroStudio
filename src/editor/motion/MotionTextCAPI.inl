motion_editor_result_t MotionEditor_AddText(
    motion_editor_session_t session, uint32_t parent_local_idx, const char* name,
    const char* text, const char* font_family, float font_size, uint32_t argb,
    uint16_t font_weight, uint8_t anchor, uint8_t italic,
    float x, float y, uint32_t* out_node_local_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!text || !font_family || std::strlen(text)>65536u || std::strlen(font_family)>256u ||
        !std::isfinite(font_size) || font_size<0.1f || font_size>4096.0f ||
        font_weight<1u || font_weight>1000u || anchor>2u || italic>1u ||
        !std::isfinite(x) || !std::isfinite(y)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "invalid Motion text properties");
    }
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded || session->artboardIdx>=session->builder.artboards.size())
        return SetErr(MOTION_EDITOR_ERR_NOT_LOADED,"no document loaded");
    auto& b=session->builder;
    const auto range=b.artboards[session->artboardIdx].nodesRange;
    const auto parentGlobal=range.count>0u
        ? range.offset+std::min(parent_local_idx,range.count-1u)
        : kMotionInvalidIndex;
    MotionNodeDef node{};
    node.kind=MotionNodeKind::Shape;
    node.name=b.InternString(name&&name[0]!='\0'?name:"Text");
    node.parentNodeIdx=parentGlobal;
    node.x=x;node.y=y;
    const auto global=InsertArtboardNode(b,session->artboardIdx,node);
    if(parentGlobal!=kMotionInvalidIndex)
        AppendU32IndexToRange(b,b.nodes[parentGlobal].childrenRange,global);
    AppendU32IndexToRange(b,b.artboards[session->artboardIdx].renderOrderRange,global);
    MotionTextDef style{};
    style.ownerNodeIdx=global;style.text=b.InternString(text);style.fontFamily=b.InternString(font_family);
    style.fontSize=font_size;style.argb=argb;style.fontWeight=font_weight;style.anchor=anchor;style.italic=italic;
    b.texts.push_back(style);
    std::string error;
    if(!session->RebuildAndSwapFromBuilder(&error))return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED,error);
    if(out_node_local_idx)*out_node_local_idx=range.count;
    ClearErr();
    return MOTION_EDITOR_OK;
}
