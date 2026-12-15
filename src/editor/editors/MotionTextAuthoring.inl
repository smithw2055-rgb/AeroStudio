namespace {
bool ValidMotionText(const MotionAuthoringController::TextView& text){
    return text.text.size()<=65536u&&text.text.find('\0')==std::string::npos&&
        text.fontFamily.size()<=256u&&text.fontFamily.find('\0')==std::string::npos&&
        std::isfinite(text.fontSize)&&text.fontSize>=0.1f&&text.fontSize<=4096.0f&&
        text.fontWeight>=1u&&text.fontWeight<=1000u&&text.anchor<=2u;
}
}

bool MotionAuthoringController::GetText(std::uint32_t nodeLocalIdx,TextView& out) const{
    if(!loaded_||IsAnim2d()||!EnsureCachedDocView())return false;
    const auto& doc=cachedDocOwner_.View();
    const auto ai=ActiveArtboardIndex();
    if(ai>=doc.artboards.size())return false;
    const auto range=doc.artboards[ai].nodesRange;
    if(nodeLocalIdx>=range.count)return false;
    const auto global=range.offset+nodeLocalIdx;
    for(const auto& t:doc.texts){
        if(t.ownerNodeIdx!=global)continue;
        out={std::string(doc.ResolveString(t.text)),std::string(doc.ResolveString(t.fontFamily)),
            t.fontSize,t.argb,t.fontWeight,t.anchor,t.italic!=0u};
        const auto binding=std::find_if(doc.textPaths.begin(),doc.textPaths.end(),
            [=](const auto& path){return path.ownerNodeIdx==global;});
        if(binding!=doc.textPaths.end()) {
            out.pathAttached=true;
            out.pathOffsetIsPercent=binding->offsetIsPercent!=0u;
            out.pathReversed=binding->side==1u;
            out.pathStartOffset=binding->startOffset;
        }
        return true;
    }
    return false;
}

bool MotionAuthoringController::AddText(std::uint32_t parentNodeIndex,std::string_view name,
    const TextView& text,float x,float y,std::uint32_t* outNodeIndex){
    if(!loaded_||!session_||IsAnim2d()||liveDragActive_||!ValidMotionText(text)||
        !std::isfinite(x)||!std::isfinite(y)||name.size()>256u||name.find('\0')!=std::string_view::npos)return false;
    std::vector<std::uint8_t> before,after;
    if(!CaptureAmobSnapshot(before))return false;
    const std::string label(name);
    std::uint32_t added=MOTION_EDITOR_INVALID_INDEX;
    if(MotionEditor_AddText(session_,parentNodeIndex,label.c_str(),text.text.c_str(),text.fontFamily.c_str(),
        text.fontSize,text.argb,text.fontWeight,text.anchor,text.italic?1u:0u,x,y,&added)!=MOTION_EDITOR_OK){
        (void)RestoreAmobSnapshot(before);return false;
    }
    InvalidateCachedDocView();
    if(!CaptureAmobSnapshot(after)){
        (void)RestoreAmobSnapshot(before);return false;
    }
    if(!CommitAmobSnapshotChange("Add Motion Text",std::move(before),std::move(after)))return false;
    (void)SelectNode(added);
    if(outNodeIndex)*outNodeIndex=added;
    return true;
}

bool MotionAuthoringController::SetText(std::uint32_t nodeLocalIdx,const TextView& text){
    using namespace aero::motion;
    if(!loaded_||!session_||IsAnim2d()||liveDragActive_||!ValidMotionText(text)||!EnsureCachedDocView())return false;
    const auto& doc=cachedDocOwner_.View();
    const auto ai=ActiveArtboardIndex();
    if(ai>=doc.artboards.size()||nodeLocalIdx>=doc.artboards[ai].nodesRange.count)return false;
    const auto global=doc.artboards[ai].nodesRange.offset+nodeLocalIdx;
    const auto row=std::find_if(doc.texts.begin(),doc.texts.end(),[=](const auto& t){return t.ownerNodeIdx==global;});
    if(row==doc.texts.end())return false;
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc,builder);
    auto& t=builder.texts[static_cast<std::size_t>(row-doc.texts.begin())];
    t.text=builder.InternString(text.text);t.fontFamily=builder.InternString(text.fontFamily);
    t.fontSize=text.fontSize;t.argb=text.argb;t.fontWeight=text.fontWeight;t.anchor=text.anchor;
    t.italic=text.italic?1u:0u;
    if(text.pathAttached) {
        if(!std::isfinite(text.pathStartOffset)||std::fabs(text.pathStartOffset)>1000000.0f)return false;
        auto binding=std::find_if(builder.textPaths.begin(),builder.textPaths.end(),
            [=](const auto& path){return path.ownerNodeIdx==global;});
        if(binding==builder.textPaths.end()||(binding->offsetIsPercent!=0u)!=text.pathOffsetIsPercent)return false;
        binding->startOffset=text.pathStartOffset;
        binding->side=text.pathReversed?1u:0u;
    }
    return CommitShapeListenerEdit(builder,"Edit Motion Text");
}
