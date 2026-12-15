
bool MotionAuthoringController::GetNestedArtboard(std::uint32_t node,MotionNestedArtboardView& out) const {
    using namespace aero::motion;
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto active=ActiveArtboardIndex();
    if (active>=doc.artboards.size()) return false;
    const auto r=doc.artboards[active].nodesRange;
    if (node>=r.count) return false;
    const auto& placement=doc.nodes[r.offset+node];
    if (placement.kind!=MotionNodeKind::NestedArtboard) return false;
    out={};
    out.artboardIndex=placement.targetArtboardIdx;
    for (const auto global:doc.u32Indices.subspan(placement.childrenRange.offset,placement.childrenRange.count)) {
        if (global<r.offset || global-r.offset>=r.count) continue;
        const auto& driver=doc.nodes[global];
        if (driver.kind!=MotionNodeKind::Group || driver.blendMode<1u || driver.blendMode>4u) continue;
        out.driverKind=driver.blendMode==4u ? 0u : driver.blendMode;
        out.driverIndex=driver.targetArtboardIdx;
        if (out.driverKind!=3u) {
            out.speed=std::fabs(driver.x)>1e-4f ? std::fabs(driver.x) : 1.0f;
            out.playing=driver.opacity>=0.5f;
        }
        break;
    }
    return true;
}

bool MotionAuthoringController::AddNestedArtboard(std::uint32_t artboardIndex,std::string_view name,
    std::uint32_t parentNodeIndex,std::uint32_t* outNodeIndex) {
    if (!loaded_ || !session_ || IsAnim2d() || liveDragActive_) return false;
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before)) return false;
    std::uint32_t node=MOTION_EDITOR_INVALID_INDEX;
    const std::string ownedName(name);
    if (MotionEditor_AddNestedArtboard(session_,artboardIndex,ownedName.c_str(),parentNodeIndex,&node)!=MOTION_EDITOR_OK) return false;
    InvalidateCachedDocView();
    if (!CaptureAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    if (!CommitAmobSnapshotChange("Add Nested Artboard",std::move(before),std::move(after))) return false;
    (void)SelectNode(node);
    if (outNodeIndex) *outNodeIndex=node;
    return true;
}

bool MotionAuthoringController::SetNestedArtboard(std::uint32_t node,const MotionNestedArtboardView& value) {
    if (!loaded_ || !session_ || IsAnim2d() || liveDragActive_) return false;
    MotionNestedArtboardView current;
    if (!GetNestedArtboard(node,current)) return false;
    if (current.artboardIndex==value.artboardIndex && current.driverKind==value.driverKind &&
        (value.driverKind==0u || current.driverIndex==value.driverIndex) &&
        current.speed==value.speed && current.playing==value.playing) return true;
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before)) return false;
    if (MotionEditor_SetNestedArtboard(session_,node,value.artboardIndex,value.driverKind,value.driverIndex,
        value.speed,value.playing)!=MOTION_EDITOR_OK) return false;
    InvalidateCachedDocView();
    if (!CaptureAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    return CommitAmobSnapshotChange("Edit Nested Artboard",std::move(before),std::move(after));
}
