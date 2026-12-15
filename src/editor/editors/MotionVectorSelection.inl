// Included in MotionAuthoringController.cpp, inside aero_studio.
namespace {

struct MotionEditorVectorSample {
    std::vector<aero::motion::MotionEvaluatedNodePose> poses;
    std::vector<aero::motion::MotionMat2D> world;
};

bool SampleMotionEditorVectors(const MotionAuthoringController& editor,
    const aero::motion::MotionDocumentView& doc, MotionEditorVectorSample& sample) {
    using namespace aero::motion;
    const auto artboard=editor.ActiveArtboardIndex();
    if (artboard>=doc.artboards.size()) return false;
    const auto& ab=doc.artboards[artboard];
    const auto count=ab.nodesRange.count;
    if (count==0u) return false;
    if (editor.IsScrubPoseActive()) {
        const auto clip=editor.ScrubClipIndex();
        if (clip<ab.clipsRange.count) {
            UnifiedMotionRuntime::EvaluateNestedArtboardPose(doc,artboard,2u,clip,
                editor.ScrubTimeSec(),1.0f,true,sample.poses,sample.world);
            if (sample.poses.size()==count && sample.world.size()==count) return true;
        }
    }

    // The editor instance remains authoritative outside timeline scrubbing.
    sample.poses.clear();
    sample.world.clear();
    if (!editor.ComputeNodeWorldMatrices(sample.world) || sample.world.size()!=count) return false;
    const auto poses=editor.GetEvaluatedNodes();
    if (poses.size()!=count) return true; // The shared picker falls back to rest pose fields.
    sample.poses.resize(count);
    for (std::size_t i=0u;i<poses.size();++i) {
        auto& dst=sample.poses[i];
        const auto& src=poses[i];
        dst.hidden=src.hidden!=0u;
        dst.opacity=src.opacity;
        dst.hasStrokeWidthOverride=src.has_stroke_width_override!=0u;
        dst.strokeWidthOverride=src.stroke_width;
        dst.hasFillColorOverride=src.has_fill_override!=0u;
        dst.fillColorOverride=src.fill_color_rgba;
        dst.hasStrokeColorOverride=src.has_stroke_override!=0u;
        dst.strokeColorOverride=src.stroke_color_rgba;
    }
    return true;
}
}

std::uint32_t MotionAuthoringController::PickVectorNodeAtArtboardPoint(float x,float y,float tolerance) const {
    using namespace aero::motion;
    if (IsAnim2d() || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(tolerance) ||
        !EnsureCachedDocView()) return MOTION_EDITOR_INVALID_INDEX;
    const auto& doc=cachedDocOwner_.View();
    MotionEditorVectorSample sample;
    if (!SampleMotionEditorVectors(*this,doc,sample)) return MOTION_EDITOR_INVALID_INDEX;
    return PickMotionVectorNode(doc,ActiveArtboardIndex(),{sample.poses.data(),sample.poses.size()},
        {sample.world.data(),sample.world.size()},x,y,std::clamp(tolerance,0.0f,25.0f));
}

std::uint32_t MotionAuthoringController::PickEvaluatedVectorNodeAtArtboardPoint(float x,float y,float tolerance,
    const aero::motion::MotionDocumentView& doc,std::uint32_t artboardIndex,
    aero::motion::ConstSpan<aero::motion::MotionEvaluatedNodePose> poses,
    const std::vector<aero::motion::MotionMat2D>& world,std::uint32_t activeMachineIdx) {
    // Interactive Preview uses the same strict hit as MotionView; mouse-selection
    // tolerance is deliberately applied only by PickVectorNodeAtArtboardPoint.
    (void)tolerance;
    return aero::motion::PickMotionVectorNode(doc,artboardIndex,poses,{world.data(),world.size()},x,y,0.0f,true,activeMachineIdx);
}

bool MotionAuthoringController::GetVectorCanvasBounds(std::uint32_t idx,MotionVectorCanvasBounds& out) const {
    using namespace aero::motion;
    if (IsAnim2d() || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    MotionEditorVectorSample sample;
    if (!SampleMotionEditorVectors(*this,doc,sample) || idx>=sample.world.size()) return false;
    MotionVectorLocalBounds bounds;
    if (!GetMotionVectorLocalBounds(doc,ActiveArtboardIndex(),{sample.poses.data(),sample.poses.size()},
        {sample.world.data(),sample.world.size()},idx,bounds)) return false;
    out={};
    out.transform=sample.world[idx];
    out.left=bounds.left;
    out.top=bounds.top;
    out.right=bounds.right;
    out.bottom=bounds.bottom;
    out.skinned=bounds.skinned;
    return true;
}
