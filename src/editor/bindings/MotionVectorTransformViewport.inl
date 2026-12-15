namespace {

aero::Matrix2D MotionVectorBoxMatrix(const aero::motion::MotionMat2D& m) {
    return {m.m00,m.m01,m.m10,m.m11,m.tx,m.ty};
}

std::array<aero::Point,4> MotionVectorBoxCorners(const MotionAuthoringController::MotionVectorCanvasBounds& b) {
    return {{{b.left,b.top},{b.right,b.top},{b.right,b.bottom},{b.left,b.bottom}}};
}

aero::Point MotionVectorRotateKnob(const MotionAuthoringController::MotionVectorCanvasBounds& b,float units) {
    const auto m=MotionVectorBoxMatrix(b.transform);
    auto a=m.TransformPoint({(b.left+b.right)*0.5f,b.top});
    const auto c=m.TransformPoint({(b.left+b.right)*0.5f,(b.top+b.bottom)*0.5f});
    const float len=std::hypot(a.x-c.x,a.y-c.y);
    if (len>1e-4f) {
        a.x+=(a.x-c.x)*20.0f*units/len;
        a.y+=(a.y-c.y)*20.0f*units/len;
    } else {
        a.y-=20.0f*units;
    }
    return a;
}

} // namespace

bool StudioWorkbenchSession::IsMotionVectorTransformMode() const noexcept {
    return motionEditor_.IsLoaded() && !motionEditor_.IsAnim2d() && motionStageMode_==MotionStageMode::Design &&
        (motionToolId_=="select" || motionToolId_=="move" || motionToolId_=="scale" || motionToolId_=="rotate");
}

bool StudioWorkbenchSession::BeginMotionNodeDrag(std::uint32_t idx, StudioGizmoAxis axis, float x, float y) {
    if (motionGizmoDragging_ || idx==MOTION_EDITOR_INVALID_INDEX || IsMotionNodeLocked(idx)) return false;
    const auto nodes=motionEditor_.GetNodes();
    std::vector<aero::motion::MotionMat2D> world;
    if (idx>=nodes.size() || !motionEditor_.ComputeNodeWorldMatrices(world) || idx>=world.size()) return false;
    const auto& n=nodes[idx];
    aero::Matrix2D parentInverse{};
    if (n.parentIndex<world.size() && !MotionVectorBoxMatrix(world[n.parentIndex]).TryInvert(parentInverse)) return false;
    if (!motionEditor_.BeginLiveDrag()) return false;
    motionVectorDrag_={};
    motionGizmoDragging_=true;
    activeGizmoAxis_=hoveredGizmoAxis_=axis;
    motionDragNodeIdx_=idx;
    motionDragStartArtX_=x; motionDragStartArtY_=y;
    motionDragPivotArtX_=world[idx].tx; motionDragPivotArtY_=world[idx].ty;
    motionDragNodeStartX_=n.x; motionDragNodeStartY_=n.y;
    motionDragNodeStartRot_=n.rotationRad;
    motionDragNodeStartScaleX_=n.scaleX; motionDragNodeStartScaleY_=n.scaleY;
    motionDragNodeStartOpacity_=n.opacity;
    motionDragNodeStartHidden_=n.hidden;
    motionDragParentInv00_=parentInverse.m00; motionDragParentInv01_=parentInverse.m01;
    motionDragParentInv10_=parentInverse.m10; motionDragParentInv11_=parentInverse.m11;
    return true;
}

bool StudioWorkbenchSession::BeginMotionVectorViewportInteraction(float x,float y) {
    // IK/rig/pen/point tools retain their own hit priorities and live transactions.
    if (motionToolId_!="select" && motionToolId_!="move" && motionToolId_!="scale" && motionToolId_!="rotate") return false;
    const bool edit=IsMotionVectorTransformMode();
    const float units=MotionPenUnitsPerPixel();
    const auto sel=motionEditor_.SelectedNodeIndex();
    MotionAuthoringController::MotionVectorCanvasBounds bounds{};
    if (edit && sel!=MOTION_EDITOR_INVALID_INDEX && !IsMotionNodeLocked(sel) &&
        motionEditor_.GetVectorCanvasBounds(sel,bounds) && !bounds.skinned) {
        const auto m=MotionVectorBoxMatrix(bounds.transform);
        if ((motionToolId_=="scale" || motionToolId_=="select") &&
            bounds.right-bounds.left>1e-4f && bounds.bottom-bounds.top>1e-4f) {
            const auto corners=MotionVectorBoxCorners(bounds);
            for (std::size_t i=0u;i<corners.size();++i) {
                const auto corner=m.TransformPoint(corners[i]);
                if (std::hypot(x-corner.x,y-corner.y)>8.0f*units) continue;
                aero::Matrix2D inv{};
                if (m.TryInvert(inv) && BeginMotionNodeDrag(sel,StudioGizmoAxis::Center,x,y)) {
                    motionVectorDrag_.kind=MotionVectorDragKind::Resize;
                    motionVectorDrag_.artToNode=inv;
                    motionVectorDrag_.anchorLocal=corners[(i+2u)%4u];
                    motionVectorDrag_.handleSpanLocal={corners[i].x-motionVectorDrag_.anchorLocal.x,
                                                       corners[i].y-motionVectorDrag_.anchorLocal.y};
                    (void)RenderMotionViewportAndPublishTexture();
                    return true;
                }
            }
        } else if (motionToolId_=="rotate") {
            const auto knob=MotionVectorRotateKnob(bounds,units);
            if (std::hypot(x-knob.x,y-knob.y)<=9.0f*units &&
                BeginMotionNodeDrag(sel,StudioGizmoAxis::Z,x,y)) {
                motionVectorDrag_.kind=MotionVectorDragKind::Rotate;
                motionVectorDrag_.anchorLocal={(bounds.left+bounds.right)*0.5f,(bounds.top+bounds.bottom)*0.5f};
                const auto center=m.TransformPoint(motionVectorDrag_.anchorLocal);
                motionDragPivotArtX_=center.x;
                motionDragPivotArtY_=center.y;
                (void)RenderMotionViewportAndPublishTexture();
                return true;
            }
        }
    }
    const auto picked=motionEditor_.PickVectorNodeAtArtboardPoint(x,y,5.0f*units);
    if (picked==MOTION_EDITOR_INVALID_INDEX) return false;
    const bool changed=picked!=sel || inspectorShowingMotionState_ || inspectorShowingAsset_;
    (void)motionEditor_.SelectNode(picked);
    inspectorShowingMotionState_=false;
    inspectorShowingAsset_=false;
    if (edit && (motionToolId_=="select" || motionToolId_=="move") && !IsMotionNodeLocked(picked) &&
        motionEditor_.GetVectorCanvasBounds(picked,bounds)) {
        if (bounds.skinned) {
            if (motionToolId_=="move")
                AppendConsoleLog(ConsoleSeverity::Info,"Motion","This vector is bone-driven. Move its bones or remove the binding first.");
        } else if (BeginMotionNodeDrag(picked,StudioGizmoAxis::XY,x,y)) {
            motionVectorDrag_.kind=MotionVectorDragKind::Move;
        }
    }
    if (changed) {
        SyncMotionHierarchyToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
    }
    (void)RenderMotionViewportAndPublishTexture();
    return true;
}

void StudioWorkbenchSession::UpdateMotionVectorViewportDrag(float x,float y,int modifiers) {
    if (motionDragNodeIdx_==MOTION_EDITOR_INVALID_INDEX) return;
    auto& drag=motionVectorDrag_;
    drag.modifiers=modifiers;
    const float dx=x-motionDragStartArtX_, dy=y-motionDragStartArtY_;
    if (!drag.changed && std::hypot(dx,dy)<2.0f*MotionPenUnitsPerPixel()) return;
    float px=motionDragNodeStartX_, py=motionDragNodeStartY_, angle=motionDragNodeStartRot_;
    float sx=motionDragNodeStartScaleX_, sy=motionDragNodeStartScaleY_;
    if (drag.kind==MotionVectorDragKind::Move) {
        px+=motionDragParentInv00_*dx+motionDragParentInv01_*dy;
        py+=motionDragParentInv10_*dx+motionDragParentInv11_*dy;
        if (gizmoSnapEnabled_ && snapTranslateStep_>1e-4f) {
            px=std::round(px/snapTranslateStep_)*snapTranslateStep_;
            py=std::round(py/snapTranslateStep_)*snapTranslateStep_;
        }
    } else if (drag.kind==MotionVectorDragKind::Resize) {
        const float lx=drag.artToNode.m00*dx+drag.artToNode.m01*dy;
        const float ly=drag.artToNode.m10*dx+drag.artToNode.m11*dy;
        const float w=drag.handleSpanLocal.x, h=drag.handleSpanLocal.y;
        float fx=1.0f+lx/w, fy=1.0f+ly/h;
        const bool proportional=(modifiers&1)!=0; // Shift: keep the authored aspect ratio.
        if (proportional) fx=fy=1.0f+(lx*w+ly*h)/(w*w+h*h);
        auto scale=[&](float value,float f,bool snap) {
            float mag=std::clamp(std::fabs(value)*std::clamp(f,0.01f,100.0f),0.01f,1000.0f);
            if (snap && gizmoSnapEnabled_ && snapScaleStep_>1e-4f)
                mag=std::clamp(std::round(mag/snapScaleStep_)*snapScaleStep_,0.01f,1000.0f);
            return std::copysign(mag,value);
        };
        sx=scale(sx,fx,true);
        sy=scale(sy,proportional?sx/motionDragNodeStartScaleX_:fy,!proportional);
    } else if (drag.kind==MotionVectorDragKind::Rotate) {
        const auto azimuth=[&](float ax,float ay) {
            ax-=motionDragPivotArtX_; ay-=motionDragPivotArtY_;
            return std::atan2(motionDragParentInv10_*ax+motionDragParentInv11_*ay,
                              motionDragParentInv00_*ax+motionDragParentInv01_*ay);
        };
        angle+=WrapAngleDelta(azimuth(x,y)-azimuth(motionDragStartArtX_,motionDragStartArtY_));
        if (gizmoSnapEnabled_ && snapRotateStepDeg_>1e-4f) {
            const float step=snapRotateStepDeg_*0.017453292519943f;
            angle=std::round(angle/step)*step;
        }
    }
    if (drag.kind==MotionVectorDragKind::Resize || drag.kind==MotionVectorDragKind::Rotate) {
        // Keep the opposite corner (resize) or bounds center (rotate) pinned
        // in the parent space even when the node's authored pivot is elsewhere.
        const auto a=drag.anchorLocal;
        const float oldC=std::cos(motionDragNodeStartRot_), oldS=std::sin(motionDragNodeStartRot_);
        const float newC=std::cos(angle), newS=std::sin(angle);
        const float oldX=motionDragNodeStartScaleX_*a.x, oldY=motionDragNodeStartScaleY_*a.y;
        const float newX=sx*a.x,newY=sy*a.y;
        px+=oldC*oldX-oldS*oldY-(newC*newX-newS*newY);
        py+=oldS*oldX+oldC*oldY-(newS*newX+newC*newY);
    }
    if (!std::isfinite(px)||!std::isfinite(py)||!std::isfinite(angle)||!std::isfinite(sx)||!std::isfinite(sy)) return;
    drag.changed |= motionEditor_.PatchNodeRestTransformLive(motionDragNodeIdx_,px,py,angle,sx,sy,
        motionDragNodeStartOpacity_,motionDragNodeStartHidden_);
    (void)RenderMotionViewportAndPublishTexture();
}

void StudioWorkbenchSession::DrawMotionVectorTransformOverlay(std::vector<std::uint8_t>& rgba,std::uint32_t w,std::uint32_t h,
                                                               float originX,float originY,float scale) const {
    const auto sel=motionEditor_.SelectedNodeIndex();
    MotionAuthoringController::MotionVectorCanvasBounds b{};
    if (!motionEditor_.GetVectorCanvasBounds(sel,b)) return;
    const auto m=MotionVectorBoxMatrix(b.transform);
    auto corners=MotionVectorBoxCorners(b);
    for (auto& p:corners) p=m.TransformPoint(p);
    const bool readOnly=IsMotionNodeLocked(sel)||b.skinned;
    const StudioColor outline=readOnly ? StudioColor{0.72f,0.76f,0.82f,0.85f} : StudioColor{0.34f,0.80f,1.0f,0.95f};
    const auto line=[&](aero::Point a,aero::Point d) {
        DrawRgbaLine(rgba,w,h,originX+a.x*scale,originY+a.y*scale,originX+d.x*scale,originY+d.y*scale,outline,1);
    };
    const auto handle=[&](aero::Point p) {
        const float x=originX+p.x*scale,y=originY+p.y*scale;
        FillRgbaRect(rgba,w,h,x-4.5f,y-4.5f,x+4.5f,y+4.5f,outline);
        FillRgbaRect(rgba,w,h,x-2.5f,y-2.5f,x+2.5f,y+2.5f,StudioColor{0.94f,0.98f,1.0f,1.0f});
    };
    for (std::size_t i=0u;i<corners.size();++i) line(corners[i],corners[(i+1u)%4u]);
    if (readOnly) return;
    if ((motionToolId_=="select"||motionToolId_=="scale") && b.right-b.left>1e-4f && b.bottom-b.top>1e-4f) {
        for (const auto p:corners) handle(p);
    } else if (motionToolId_=="rotate") {
        const auto p=MotionVectorRotateKnob(b,1.0f/scale);
        const auto top=m.TransformPoint({(b.left+b.right)*0.5f,b.top});
        line(top,p);
        handle(p);
    }
}
