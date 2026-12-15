// Included inside aero_studio in SessionViewport.cpp.
namespace {
std::pair<float, float> ProjectVectorPoint(const aero::motion::MotionMat2D& m, float x, float y) {
    return {m.m00*x + m.m01*y + m.tx, m.m10*x + m.m11*y + m.ty};
}

std::uint32_t FindImageMeshPoint(const std::vector<MotionAuthoringController::MotionMeshPoint>& points,
    const aero::motion::MotionMat2D& m,float x,float y,float tolerance) {
    auto hit=MOTION_EDITOR_INVALID_INDEX;
    for (std::uint32_t i=0;i<points.size();++i) {
        const auto [px,py]=ProjectVectorPoint(m,points[i].x,points[i].y);
        const auto d=std::hypot(px-x,py-y);
        if (d<tolerance) { tolerance=d; hit=i; }
    }
    return hit;
}

struct ImageMeshEdgeHit {
    std::uint32_t a=0u,b=0u;
    float t=0.0f;
};

ImageMeshEdgeHit FindImageMeshEdge(const std::vector<MotionAuthoringController::MotionMeshPoint>& points,
    const std::vector<std::uint16_t>& indices,const aero::motion::MotionMat2D& m,float x,float y,float tolerance) {
    ImageMeshEdgeHit hit{};
    float best=tolerance*tolerance;
    for (std::size_t i=0;i+2u<indices.size();i+=3u) {
        for (unsigned j=0;j<3u;++j) {
            const auto a=indices[i+j],b=indices[i+(j+1u)%3u];
            if (a>=points.size() || b>=points.size() || a==b) continue;
            const auto [ax,ay]=ProjectVectorPoint(m,points[a].x,points[a].y);
            const auto [bx,by]=ProjectVectorPoint(m,points[b].x,points[b].y);
            const float dx=bx-ax,dy=by-ay,len=dx*dx+dy*dy;
            if (!(len>1e-6f)) continue;
            const float t=((x-ax)*dx+(y-ay)*dy)/len;
            if (!(t>0.001f && t<0.999f)) continue;
            const float ex=x-(ax+t*dx),ey=y-(ay+t*dy),d=ex*ex+ey*ey;
            if (d<best) { best=d; hit={a,b,t}; }
        }
    }
    return hit;
}

std::uint32_t FindImageMeshTriangle(const std::vector<MotionAuthoringController::MotionMeshPoint>& points,
    const std::vector<std::uint16_t>& indices,float x,float y) {
    for (std::size_t i=0;i+2<indices.size();i+=3) {
        if (indices[i]>=points.size() || indices[i+1]>=points.size() || indices[i+2]>=points.size()) continue;
        const auto& a=points[indices[i]]; const auto& b=points[indices[i+1]]; const auto& c=points[indices[i+2]];
        const auto side=[&](const auto& p,const auto& q){return (q.x-p.x)*(y-p.y)-(q.y-p.y)*(x-p.x);};
        const float p=side(a,b),q=side(b,c),r=side(c,a);
        if ((p>0 && q>0 && r>0) || (p<0 && q<0 && r<0)) return static_cast<std::uint32_t>(i/3);
    }
    return MOTION_EDITOR_INVALID_INDEX;
}

bool HasVectorPointHandle(const motion_editor_vector_point_t& p, int part) {
    return (p.flags & 7u) != 0u && (part == 1
        ? std::hypot(p.in_x, p.in_y) > 1e-5f : std::hypot(p.out_x, p.out_y) > 1e-5f);
}
struct PointControlHit {
    const motion_editor_vector_point_t* point = nullptr;
    int part = 0; // anchor, incoming handle, outgoing handle
};

PointControlHit FindPointEditControl(const std::vector<motion_editor_vector_point_t>& points,
    const aero::motion::MotionMat2D& m, float x, float y, float tolerance,
    std::uint32_t activePath, std::uint32_t activeVertex, bool allowHandles) {
    PointControlHit hit{};
    float best = tolerance;
    const auto test = [&](const motion_editor_vector_point_t& p, int part, float px, float py) {
        const auto [wx, wy] = ProjectVectorPoint(m, px, py);
        const float distance = std::hypot(x - wx, y - wy);
        if (distance < best) { best = distance; hit = {&p, part}; }
    };
    for (const auto& p : points) {
        test(p, 0, p.x, p.y);
        if (!allowHandles || p.path_index != activePath || p.vertex_index != activeVertex) continue;
        if (HasVectorPointHandle(p, 1)) test(p, 1, p.x+p.in_x, p.y+p.in_y);
        if (HasVectorPointHandle(p, 2)) test(p, 2, p.x+p.out_x, p.y+p.out_y);
    }
    return hit;
}

struct PointEditHit {
    float distanceSquared;
    float t = 0.0f;
    std::uint32_t path = MOTION_EDITOR_INVALID_INDEX;
    std::uint32_t start = 0u;
};

PointEditHit FindPointEditSegment(const MotionAuthoringController& editor, std::uint32_t node,
    const std::vector<motion_editor_vector_point_t>& points, const aero::motion::MotionMat2D& m,
    float x, float y, float tolerance) {
    PointEditHit hit{tolerance*tolerance};
    using P = std::pair<float,float>;
    const auto mix = [](P a, P b, float t) {
        return P{a.first+(b.first-a.first)*t, a.second+(b.second-a.second)*t};
    };
    const auto dist = [&](P p) {
        const float dx=x-p.first, dy=y-p.second;
        return dx*dx+dy*dy;
    };
    const auto projectedT = [&](P p, P q) {
        const float dx=q.first-p.first, dy=q.second-p.second;
        const float l=dx*dx+dy*dy;
        return l > 1e-8f ? std::clamp(((x-p.first)*dx+(y-p.second)*dy)/l, 0.0f, 1.0f) : 0.0f;
    };
    for (std::size_t first=0; first<points.size();) {
        std::size_t end=first+1;
        while (end<points.size() && points[end].path_index==points[first].path_index) ++end;
        const bool closed = end-first>2 && editor.IsVectorPointPathClosed(node,points[first].path_index);
        for (std::size_t i=first; i+1<end || (closed && i<end); ++i) {
            const auto& a=points[i];
            const auto& b=points[i+1<end?i+1:first];
            const P p=ProjectVectorPoint(m,a.x,a.y), q=ProjectVectorPoint(m,b.x,b.y);
            float t = 0.0f, d = 0.0f;
            if (!HasVectorPointHandle(a,2) && !HasVectorPointHandle(b,1)) {
                t=projectedT(p,q);
                d=dist(mix(p,q,t));
            } else {
                const P h1=HasVectorPointHandle(a,2)?ProjectVectorPoint(m,a.x+a.out_x,a.y+a.out_y):p;
                const P h2=HasVectorPointHandle(b,1)?ProjectVectorPoint(m,b.x+b.in_x,b.y+b.in_y):q;
                const auto cubic = [&](float u) {
                    const P l=mix(p,h1,u), mid=mix(h1,h2,u), r=mix(h2,q,u);
                    return mix(mix(l,mid,u),mix(mid,r,u),u);
                };
                if (x<std::min({p.first,q.first,h1.first,h2.first})-tolerance ||
                    x>std::max({p.first,q.first,h1.first,h2.first})+tolerance ||
                    y<std::min({p.second,q.second,h1.second,h2.second})-tolerance ||
                    y>std::max({p.second,q.second,h1.second,h2.second})+tolerance) continue;
                // Seed several nearby intervals, then refine the actual cubic,
                // not its polyline: this keeps insertion precise at any zoom.
                constexpr int steps=24;
                float approx=std::numeric_limits<float>::max();
                P last=p;
                int best=1;
                for (int k=1;k<=steps;++k) {
                    const auto next=cubic(static_cast<float>(k)/steps);
                    const float u=projectedT(last,next);
                    const float sq=dist(mix(last,next,u));
                    if (sq<approx) { approx=sq; best=k; }
                    last=next;
                }
                float lo=static_cast<float>(std::max(0,best-2))/steps;
                float hi=static_cast<float>(std::min(steps,best+1))/steps;
                for (int k=0;k<19;++k) {
                    const float l=(2.0f*lo+hi)/3.0f, r=(lo+2.0f*hi)/3.0f;
                    if (dist(cubic(l))<dist(cubic(r))) hi=r; else lo=l;
                }
                t=(lo+hi)*0.5f;
                d=dist(cubic(t));
            }
            if (d<hit.distanceSquared && t>0.001f && t<0.999f)
                hit={d,t,a.path_index,a.vertex_index};
        }
        first=end;
    }
    return hit;
}
}

bool StudioWorkbenchSession::IsMotionPointEditMode() const noexcept {
    return activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded() && !motionEditor_.IsAnim2d() &&
        ((motionStageMode_ == MotionStageMode::Design &&
            (motionToolId_ == "points" || motionToolId_ == "weight" || (motionToolId_ == "pen" && motionPenEditing_))) ||
         (motionStageMode_ == MotionStageMode::Animate && motionToolId_ == "points" && !motionEditor_.IsPlaying()));
}

void StudioWorkbenchSession::RefreshMotionPointCursor(float ax, float ay) {
    motionPointCursor_ = StudioCursorShape::Arrow;
    if (!IsMotionPointEditMode()) return;

    const auto& gesture = motionPointPointer_;
    if (gesture.pressed) {
        motionPointCursor_ = (gesture.part == 0 || gesture.part == 4) ? StudioCursorShape::PathAnchor : StudioCursorShape::Hand;
        return;
    }
    const auto selected = motionEditor_.SelectedNodeIndex();
    if (selected == MOTION_EDITOR_INVALID_INDEX) return;
    const bool animate = motionStageMode_ == MotionStageMode::Animate;
    std::vector<aero::motion::MotionMat2D> mats;
    const auto mesh = !animate && motionToolId_ != "pen" ? motionEditor_.GetImageMeshPoints(selected) :
        std::vector<MotionAuthoringController::MotionMeshPoint>{};
    if (!mesh.empty() && motionEditor_.ComputeNodeWorldMatrices(mats) && selected < mats.size()) {
        const auto& m=mats[selected];
        const float det=m.m00*m.m11-m.m01*m.m10;
        if (std::fabs(det)<=1e-6f || IsMotionNodeLocked(selected)) { motionPointCursor_=StudioCursorShape::NotAllowed; return; }
        if (FindImageMeshPoint(mesh,m,ax,ay,8.0f*MotionPenUnitsPerPixel())!=MOTION_EDITOR_INVALID_INDEX)
            motionPointCursor_=StudioCursorShape::PathAnchor;
        return;
    }
    const auto points = animate ? motionEditor_.SampleVectorPoints(selected, &mats) : motionEditor_.GetVectorPoints(selected);
    if (points.empty() || (!animate && !motionEditor_.ComputeNodeWorldMatrices(mats)) || selected >= mats.size()) return;
    const auto& m = mats[selected];
    const float det = m.m00*m.m11 - m.m01*m.m10;
    const float units = MotionPenUnitsPerPixel();
    const auto control = FindPointEditControl(points, m, ax, ay, 8.0f * units,
        gesture.path, gesture.vertex, gesture.node == selected);
    const bool cannotEdit = IsMotionNodeLocked(selected) || std::fabs(det) <= 1e-6f;
    if (control.point) {
        const bool locked = cannotEdit || (animate && !motionEditor_.CanAnimateVectorPoint(
            selected, control.point->path_index, control.point->vertex_index));
        motionPointCursor_ = locked ? StudioCursorShape::NotAllowed
            : (control.part == 0 ? StudioCursorShape::PathAnchor : StudioCursorShape::Hand);
    } else if (!animate && FindPointEditSegment(motionEditor_, selected, points, m, ax, ay, 7.0f * units).path
               != MOTION_EDITOR_INVALID_INDEX) {
        motionPointCursor_ = cannotEdit ? StudioCursorShape::NotAllowed : StudioCursorShape::PathSegment;
    }
}

void StudioWorkbenchSession::BeginMotionPointPointer(float ax, float ay, int modifiers) {
    if (motionPointPointer_.pressed) EndMotionPointPointer(true);
    const bool shift = (modifiers & 1) != 0;
    const bool ctrl = (modifiers & 2) != 0;
    const bool alt = (modifiers & 4) != 0;
    auto& drag = motionPointPointer_;
    // In Smart Pen, editing a selection must not trap the pen in point mode.
    // Start the actual draft on this same pointer-down so a first drag can
    // pull Bézier handles without a second click or a change of tools.
    const auto startNewContour = [&]() {
        if (motionToolId_ != "pen" || !motionPenEditing_ || ctrl || alt) return false;
        float width = 0.0f, height = 0.0f;
        if (!motionEditor_.GetArtboardSize(width, height) ||
            !(ax >= 0.0f && ay >= 0.0f && ax <= width && ay <= height)) return false;

        motionPenDraft_.Clear();
        const float units = MotionPenUnitsPerPixel();
        if (motionPenDraft_.Down(ax, ay, 9.0f * units, 2.5f * units) != MotionPenDraft::Press::Place) return false;
        motionPenEditing_ = false;
        drag = {};
        SyncMotionStageToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    };
    if (shift && startNewContour()) return;
    const auto selected = motionEditor_.SelectedNodeIndex();
    const bool animate = motionStageMode_ == MotionStageMode::Animate;
    if (animate && ctrl) return; // Topology is edited only in Design.
    std::vector<aero::motion::MotionMat2D> mats;
    const auto mesh = !animate && motionToolId_ != "pen" ? motionEditor_.GetImageMeshPoints(selected) :
        std::vector<MotionAuthoringController::MotionMeshPoint>{};
    if (!mesh.empty() && motionEditor_.ComputeNodeWorldMatrices(mats) && selected<mats.size() && !IsMotionNodeLocked(selected)) {
        const auto& m=mats[selected];
        const float det=m.m00*m.m11-m.m01*m.m10;
        if (std::fabs(det)<=1e-6f) return;
        const float px=ax-m.tx, py=ay-m.ty;
        const float x=(m.m11*px-m.m01*py)/det, y=(m.m00*py-m.m10*px)/det;
        if (motionToolId_=="points" && ctrl) {
            const float units=MotionPenUnitsPerPixel();
            if (FindImageMeshPoint(mesh,m,ax,ay,5.0f*units)==MOTION_EDITOR_INVALID_INDEX) {
                const auto triangles=motionEditor_.GetImageMeshTriangles(selected);
                const auto edge=FindImageMeshEdge(mesh,triangles,m,ax,ay,6.0f*units);
                std::uint32_t newPoint=static_cast<std::uint32_t>(mesh.size());
                bool edited=false;
                if (alt) {
                    if (edge.a!=edge.b && motionEditor_.UnwrapImageMeshWithSeams(selected,0,{{edge.a,edge.b}})) {
                        drag={};
                        SyncAfterMotionPointEdit();
                    } else {
                        AppendConsoleLog(ConsoleSeverity::Warn,"Image Mesh","Ctrl+Alt-click a shared edge that separates two UV charts.");
                    }
                    return;
                }
                if (edge.a!=edge.b) {
                    edited=motionEditor_.SplitImageMeshEdge(selected,0,edge.a,edge.b,edge.t,&newPoint);
                } else {
                    const auto triangle=FindImageMeshTriangle(mesh,triangles,x,y);
                    if (triangle!=MOTION_EDITOR_INVALID_INDEX) {
                        const auto i=static_cast<std::size_t>(triangle)*3u;
                        const auto& a=mesh[triangles[i]]; const auto& b=mesh[triangles[i+1u]]; const auto& c=mesh[triangles[i+2u]];
                        const double bx=double(b.x)-a.x, by=double(b.y)-a.y;
                        const double cx=double(c.x)-a.x, cy=double(c.y)-a.y;
                        const double tx=double(x)-a.x, ty=double(y)-a.y;
                        const double baryDet=bx*cy-by*cx;
                        if (std::fabs(baryDet)>1e-8)
                            edited=motionEditor_.InsertImageMeshFacePoint(selected,0,triangle,
                                static_cast<float>((tx*cy-ty*cx)/baryDet),static_cast<float>((bx*ty-by*tx)/baryDet));
                    }
                }
                if (edited) {
                    drag={}; drag.node=selected; drag.path=0; drag.vertex=newPoint;
                    SyncAfterMotionPointEdit();
                    return;
                }
            }
        }
        if (motionToolId_=="weight" && shift && drag.node==selected) {
            const float localPerArtboard=std::hypot(m.m00,m.m10)+std::hypot(m.m01,m.m11);
            const float radius=48.0f*MotionPenUnitsPerPixel()/localPerArtboard;
            drag.pressed=true;
            drag.world=m;
            drag.brushRadius=radius;
            drag.brushDelta=ctrl?-0.20f:0.20f;
            drag.brushSamples={{x,y,0.0f,0.0f}};
            (void)RenderMotionViewportAndPublishTexture();
            return;
        }
        const auto hit=FindImageMeshPoint(mesh,m,ax,ay,8.0f*MotionPenUnitsPerPixel());
        if (hit!=MOTION_EDITOR_INVALID_INDEX) {
            const int palette=drag.node==selected ? drag.part : 0;
            drag={}; drag.node=selected; drag.path=0; drag.vertex=hit;
            if (motionToolId_=="weight") {
                drag.part=palette;
                (void)ExecuteCommand("motion_weight_vertex");
            } else {
                drag.part=alt?5:4; // 4: rest position; 5: texture UV.
                if (alt) {
                    float minX=mesh[hit].x,maxX=minX,minY=mesh[hit].y,maxY=minY;
                    for (const auto& point : mesh) {
                        minX=(std::min)(minX,point.x); maxX=(std::max)(maxX,point.x);
                        minY=(std::min)(minY,point.y); maxY=(std::max)(maxY,point.y);
                    }
                    drag.original.in_x=mesh[hit].u; drag.original.in_y=mesh[hit].v;
                    drag.original.out_x=(std::max)(1e-4f,maxX-minX); drag.original.out_y=(std::max)(1e-4f,maxY-minY);
                }
                drag.pressed=true; drag.pressX=ax; drag.pressY=ay; drag.world=m;
                drag.original.x=mesh[hit].x; drag.original.y=mesh[hit].y; drag.pending=drag.original;
                (void)RenderMotionViewportAndPublishTexture();
            }
            return;
        }
    }
    const auto points = animate ? motionEditor_.SampleVectorPoints(selected, &mats) : motionEditor_.GetVectorPoints(selected);
    if (!points.empty() && (animate || motionEditor_.ComputeNodeWorldMatrices(mats)) && selected < mats.size() &&
        !IsMotionNodeLocked(selected)) {
        const auto& m = mats[selected];
        const float det = m.m00*m.m11 - m.m01*m.m10;
        if (std::fabs(det) > 1e-6f) {
            const auto control = FindPointEditControl(points, m, ax, ay, 8.0f * MotionPenUnitsPerPixel(),
                drag.path, drag.vertex, !ctrl && drag.node == selected);
            if (const auto* choice = control.point) {
                if (motionToolId_ == "weight") {
                    drag = {};
                    drag.node = selected;
                    drag.path = choice->path_index;
                    drag.vertex = choice->vertex_index;
                    (void)ExecuteCommand("motion_weight_vertex");
                    return;
                }
                if (animate && !motionEditor_.CanAnimateVectorPoint(selected, choice->path_index, choice->vertex_index))
                    return;
                // A rounded straight point carries its radius in in_x. Keep that
                // topology when animating, rather than treating the radius as a handle.
                if (animate && alt && control.part == 0 && !(choice->flags & 7u) && choice->in_x > 0.1f) return;
                drag.animated = animate;
                drag.keyClip = motionEditor_.ActiveClipIndex();
                drag.keyTime = motionEditor_.CurrentTime();
                const int part = control.part;
                drag.node = selected;
                drag.path = choice->path_index;
                drag.vertex = choice->vertex_index;
                if (ctrl && !alt && part==0) {
                    (void)DeleteActiveMotionPoint();
                    return;
                }
                drag.part = alt && part==0 ? 3 : part;
                drag.breakHandles = alt && part!=0;
                drag.pressed = true;
                drag.pressX = ax;
                drag.pressY = ay;
                drag.world = m;
                drag.original = *choice;
                (void)RenderMotionViewportAndPublishTexture();
                return;
            }
            if (motionToolId_ != "weight" && !animate && !alt && (ctrl || motionPenEditing_)) {
                const auto hit = FindPointEditSegment(motionEditor_, selected, points, m, ax, ay,
                    7.0f * MotionPenUnitsPerPixel());
                if (hit.path != MOTION_EDITOR_INVALID_INDEX) {
                    std::string error;
                    if (motionEditor_.SplitVectorSegment(selected, hit.path, hit.start, hit.t, &error)) {
                        drag = {};
                        drag.node = selected; drag.path = hit.path; drag.vertex = hit.start + 1u;
                        SyncAfterMotionPointEdit();
                    } else if (!error.empty()) {
                        AppendConsoleLog(ConsoleSeverity::Warn, "Vector Path", error);
                    }
                    return;
                }
            }
        }
    }
    if (startNewContour()) return;
    if (motionToolId_ == "pen") return; // Ctrl/Alt are path operations, not object selection.

    // Direct Point mode can still select a different existing shape.
    const auto hit = motionEditor_.PickVectorNodeAtArtboardPoint(ax, ay, 5.0f * MotionPenUnitsPerPixel());
    drag = {};
    if (hit != MOTION_EDITOR_INVALID_INDEX) {
        (void)motionEditor_.SelectNode(hit);
        inspectorShowingAsset_ = false;
        inspectorShowingMotionState_ = false;
        SyncMotionToUi();
    }
    (void)RenderMotionViewportAndPublishTexture();
}

void StudioWorkbenchSession::MoveMotionPointPointer(float ax, float ay) {
    auto& drag = motionPointPointer_;
    if (!drag.pressed || motionEditor_.SelectedNodeIndex() != drag.node) return;
    if (!drag.brushSamples.empty()) {
        const auto& m=drag.world;
        const float det=m.m00*m.m11-m.m01*m.m10;
        const float px=ax-m.tx, py=ay-m.ty;
        const float x=(m.m11*px-m.m01*py)/det, y=(m.m00*py-m.m10*px)/det;
        const auto& last=drag.brushSamples.back();
        if (std::isfinite(x) && std::isfinite(y) && std::hypot(x-last.x,y-last.y)>drag.brushRadius*0.08f) {
            drag.brushSamples.push_back({x,y,0.0f,0.0f});
            (void)RenderMotionViewportAndPublishTexture();
        }
        return;
    }
    const float dx = ax - drag.pressX, dy = ay - drag.pressY;
    if (!drag.animated && drag.part==5) {
        if (!drag.dragging && std::hypot(dx,dy)<2.0f*MotionPenUnitsPerPixel()) return;
        drag.dragging=true;
        const auto& m=drag.world;
        const float det=m.m00*m.m11-m.m01*m.m10;
        drag.pending.in_x=std::clamp(drag.original.in_x+(m.m11*dx-m.m01*dy)/(det*drag.original.out_x),0.0f,1.0f);
        drag.pending.in_y=std::clamp(drag.original.in_y+(m.m00*dy-m.m10*dx)/(det*drag.original.out_y),0.0f,1.0f);
        return;
    }
    if (!drag.animated && drag.part==4) {
        if (!drag.dragging && std::hypot(dx,dy)<2.0f*MotionPenUnitsPerPixel()) return;
        drag.dragging=true;
        const auto& m=drag.world;
        const float det=m.m00*m.m11-m.m01*m.m10;
        drag.pending.x=drag.original.x+(m.m11*dx-m.m01*dy)/det;
        drag.pending.y=drag.original.y+(m.m00*dy-m.m10*dx)/det;
        (void)RenderMotionViewportAndPublishTexture();
        return;
    }
    if (!drag.dragging) {
        if (std::hypot(dx, dy) < 2.0f * MotionPenUnitsPerPixel() ||
            (!drag.animated && !motionEditor_.BeginLiveDrag())) return;
        drag.dragging = true;
        if (drag.animated) (void)motionEditor_.ScrubActiveClip(drag.keyTime);
    }
    const auto& m = drag.world;
    const float det = m.m00*m.m11 - m.m01*m.m10;
    const float lx = (m.m11*dx - m.m01*dy)/det;
    const float ly = (m.m00*dy - m.m10*dx)/det;
    auto p = drag.original;
    if (drag.part == 0) {
        p.x += lx; p.y += ly;
    } else if (drag.part == 3) {
        p.flags = (p.flags & ~7u) | 1u;
        p.in_x = -lx; p.in_y = -ly;
        p.out_x = lx; p.out_y = ly;
    } else {
        if (drag.breakHandles) p.flags = (p.flags & ~7u) | 4u;
        const bool incoming = drag.part == 1;
        float& hx = incoming ? p.in_x : p.out_x;
        float& hy = incoming ? p.in_y : p.out_y;
        float& otherX = incoming ? p.out_x : p.in_x;
        float& otherY = incoming ? p.out_y : p.in_y;
        hx += lx; hy += ly;
        if ((p.flags & 1u) != 0u) {
            otherX = -hx; otherY = -hy;
        } else if ((p.flags & 2u) != 0u) {
            const float length = std::hypot(hx, hy);
            if (length > 1e-5f) {
                const float ratio = std::hypot(otherX, otherY) / length;
                otherX = -hx * ratio; otherY = -hy * ratio;
            }
        }
    }
    if (drag.animated) {
        drag.pending = p;
        (void)RenderMotionViewportAndPublishTexture();
        return;
    }
    if (motionEditor_.PatchVectorPointLive(drag.node, p)) {
        if (motionEditor_.IsScrubPoseActive()) lastMotionScrubDocPatchRev_ = UINT64_MAX;
        (void)RenderMotionViewportAndPublishTexture();
    }
}

void StudioWorkbenchSession::EndMotionPointPointer(bool cancel) {
    auto& drag = motionPointPointer_;
    if (!drag.pressed) return;
    drag.pressed = false;
    if (!drag.brushSamples.empty()) {
        auto samples=std::move(drag.brushSamples);
        drag.brushSamples.clear();
        if (!cancel && motionToolId_=="weight" && motionStageMode_==MotionStageMode::Design &&
            motionEditor_.SelectedNodeIndex()==drag.node && !IsMotionNodeLocked(drag.node)) {
            if (motionEditor_.BrushImageMeshWeightStroke(drag.node,drag.path,static_cast<std::uint32_t>((std::max)(0,drag.part)),
                samples,drag.brushRadius,drag.brushDelta)) {
                SyncAfterMotionPointEdit();
                (void)ExecuteCommand("motion_weight_vertex");
                return;
            }
        }
        (void)RenderMotionViewportAndPublishTexture();
        return;
    }
    if (!drag.dragging) {
        if (!cancel && !drag.animated && drag.part == 3) (void)ChangeActiveMotionPointKind(-1);
        return;
    }
    drag.dragging = false;
    if (!drag.animated && drag.part==5) {
        if (!cancel && motionToolId_=="points" && motionEditor_.SelectedNodeIndex()==drag.node && !IsMotionNodeLocked(drag.node) &&
            !motionEditor_.SetImageMeshPointUv(drag.node,drag.path,drag.vertex,drag.pending.in_x,drag.pending.in_y))
            AppendConsoleLog(ConsoleSeverity::Warn,"Image Mesh","That UV move would collapse or invert a texture triangle.");
        SyncAfterMotionPointEdit();
        return;
    }
    if (!drag.animated && drag.part==4) {
        if (!cancel && motionEditor_.SelectedNodeIndex()==drag.node && !IsMotionNodeLocked(drag.node) &&
            !motionEditor_.SetImageMeshPoint(drag.node,drag.path,drag.vertex,drag.pending.x,drag.pending.y))
            AppendConsoleLog(ConsoleSeverity::Warn,"Image Mesh","That move would collapse or invert a triangle.");
        SyncAfterMotionPointEdit();
        return;
    }
    if (drag.animated) {
        if (!cancel && !IsMotionNodeLocked(drag.node) && motionEditor_.SelectedNodeIndex() == drag.node &&
            motionEditor_.ActiveClipIndex() == drag.keyClip &&
            std::fabs(motionEditor_.CurrentTime() - drag.keyTime) <= 1e-4f) {
            if (motionEditor_.KeyVectorPoint(drag.node, drag.pending)) {
                motionScrubForceSeek_ = true;
                SyncAfterMotionPointEdit();
                return;
            }
            AppendConsoleLog(ConsoleSeverity::Warn, "Vector Animation", "Could not key this point.");
        }
        (void)RenderMotionViewportAndPublishTexture();
        return;
    }
    if (cancel) {
        motionEditor_.CancelLiveDrag();
    } else {
        (void)motionEditor_.EndLiveDrag(drag.part == 0 ? "Move Vector Anchor" :
            (drag.part == 3 ? "Pull Vector Handles" : "Move Bézier Handle"));
    }
    SyncAfterMotionPointEdit();
}

bool StudioWorkbenchSession::DeleteActiveMotionPoint() {
    const auto& active = motionPointPointer_;
    if (motionStageMode_ != MotionStageMode::Design || !IsMotionPointEditMode() || active.pressed || active.node == MOTION_EDITOR_INVALID_INDEX ||
        motionEditor_.SelectedNodeIndex() != active.node || IsMotionNodeLocked(active.node)) return false;
    if (motionToolId_=="points" && !motionEditor_.GetImageMeshPoints(active.node,active.path).empty()) {
        if (!motionEditor_.RemoveImageMeshInteriorPoint(active.node,active.path,active.vertex) &&
            !motionEditor_.RemoveImageMeshBoundaryPoint(active.node,active.path,active.vertex) &&
            !motionEditor_.RemoveAndRetriangulateImageMeshVertex(active.node,active.path,active.vertex)) {
            AppendConsoleLog(ConsoleSeverity::Warn,"Image Mesh",
                "Cannot remove this mesh point without breaking the surrounding faces or UVs.");
            return false;
        }
        motionPointPointer_={};
        SyncAfterMotionPointEdit();
        return true;
    }
    std::string error;
    if (!motionEditor_.RemoveVectorPoint(active.node,active.path,active.vertex,&error)) {
        if (!error.empty()) AppendConsoleLog(ConsoleSeverity::Warn,"Vector Path",error);
        return false;
    }
    motionPointPointer_ = {};
    SyncAfterMotionPointEdit();
    return true;
}

bool StudioWorkbenchSession::ChangeActiveMotionPointKind(int kind) {
    const auto& active = motionPointPointer_;
    if (motionStageMode_ != MotionStageMode::Design || !IsMotionPointEditMode() || active.pressed || active.node == MOTION_EDITOR_INVALID_INDEX ||
        motionEditor_.SelectedNodeIndex() != active.node || IsMotionNodeLocked(active.node)) return false;
    const auto all = motionEditor_.GetVectorPoints(active.node);
    auto first=std::find_if(all.begin(),all.end(),[&](const auto& v){return v.path_index==active.path;});
    if (first==all.end()) return false;
    auto end=std::find_if(first,all.end(),[&](const auto& v){return v.path_index!=active.path;});
    auto point=std::find_if(first,end,[&](const auto& v){return v.vertex_index==active.vertex;});
    if (point==end) return false;
    auto p=*point;
    const auto oldType=p.flags & 7u;
    if (kind<0) kind=oldType==0u ? 2 : 0;
    if (kind==0) {
        if (oldType==0u) return true; // Preserve a corner's existing rounding radius.
        p.flags&=~7u;
        p.in_x=p.in_y=p.out_x=p.out_y=0.0f;
    } else {
        if ((oldType & 3u)!=0u) return true;
        const bool closed=motionEditor_.IsVectorPointPathClosed(active.node,active.path);
        const auto* prev=point!=first ? &*(point-1) : (closed ? &*(end-1) : nullptr);
        const auto* next=point+1!=end ? &*(point+1) : (closed ? &*first : nullptr);
        const float ix=prev ? p.x-prev->x : 0.0f, iy=prev ? p.y-prev->y : 0.0f;
        const float ox=next ? next->x-p.x : 0.0f, oy=next ? next->y-p.y : 0.0f;
        float tx=ix+ox,ty=iy+oy;
        if (std::hypot(tx,ty)<1e-6f) { tx=next ? ox:ix; ty=next ? oy:iy; }
        if (std::hypot(tx,ty)<1e-6f) { tx=ix; ty=iy; }
        // Retain detached tangent lengths, but align their axes when smoothing.
        if (oldType!=0u) {
            if (std::hypot(p.out_x,p.out_y)>1e-5f) { tx=p.out_x; ty=p.out_y; }
            else if (std::hypot(p.in_x,p.in_y)>1e-5f) { tx=-p.in_x; ty=-p.in_y; }
        }
        const auto l=std::hypot(tx,ty);
        if (!(l>1e-6f)) return false;
        const float in=prev ? (HasVectorPointHandle(p,1) ? std::hypot(p.in_x,p.in_y) : std::hypot(ix,iy)/3.0f) : 0.0f;
        const float out=next ? (HasVectorPointHandle(p,2) ? std::hypot(p.out_x,p.out_y) : std::hypot(ox,oy)/3.0f) : 0.0f;
        p.in_x=-tx/l*in; p.in_y=-ty/l*in;
        p.out_x=tx/l*out; p.out_y=ty/l*out;
        p.flags=(p.flags&~7u)|2u;
    }
    if (!motionEditor_.BeginLiveDrag()) return false;
    if (!motionEditor_.PatchVectorPointLive(active.node,p)) {
        motionEditor_.CancelLiveDrag();
        return false;
    }
    (void)motionEditor_.EndLiveDrag(kind==0 ? "Convert to Corner Anchor" : "Convert to Smooth Anchor");
    SyncAfterMotionPointEdit();
    return true;
}

void StudioWorkbenchSession::SyncAfterMotionPointEdit() {
    transactionBus_.BreakCoalesceChain();
    SyncMotionToUi();
    SyncDocumentTabsToUi();
    SyncUndoHistoryToUi();
    if (motionEditor_.IsScrubPoseActive()) lastMotionScrubDocPatchRev_ = UINT64_MAX;
    (void)RenderMotionViewportAndPublishTexture();
    float artX = 0.0f, artY = 0.0f;
    if (MotionViewportNormToArtboard(lastPointerNormX_, lastPointerNormY_, artX, artY))
        RefreshMotionPointCursor(artX, artY);
    UpdateMouseCursor();
}

void StudioWorkbenchSession::DrawMotionPointOverlay(
    std::vector<std::uint8_t>& rgba, std::uint32_t w, std::uint32_t h, float ox, float oy, float scale,
    const std::vector<aero::motion::MotionMat2D>& poseMats) {
    const auto node = motionEditor_.SelectedNodeIndex();
    const bool animate = motionStageMode_ == MotionStageMode::Animate;
    std::vector<aero::motion::MotionMat2D> fallback;
    const auto points = animate ? motionEditor_.SampleVectorPoints(node, &fallback) : motionEditor_.GetVectorPoints(node);
    const auto mesh = !animate && motionToolId_ != "pen" ? motionEditor_.GetImageMeshPoints(node) :
        std::vector<MotionAuthoringController::MotionMeshPoint>{};
    if (points.empty() && mesh.empty()) return;
    if (!animate && node >= poseMats.size() && !motionEditor_.ComputeNodeWorldMatrices(fallback)) return;
    const auto& mats = !animate && node < poseMats.size() ? poseMats : fallback;
    if (node >= mats.size()) return;
    const auto& m = mats[node];
    const auto toPixel = [&](float x, float y) {
        const auto [ax, ay] = ProjectVectorPoint(m, x, y);
        return std::pair<float,float>{ox + scale*ax, oy + scale*ay};
    };
    constexpr StudioColor border{0.06f, 0.13f, 0.21f, 1.0f};
    constexpr StudioColor idle{0.33f, 0.73f, 1.0f, 1.0f};
    constexpr StudioColor hot{0.97f, 0.98f, 1.0f, 1.0f};
    constexpr StudioColor locked{0.62f, 0.65f, 0.72f, 1.0f};
    const auto dot = [&](float x, float y, float r, const StudioColor& color, unsigned type = 0u) {
        if (x < -8.0f || y < -8.0f || x > w+8.0f || y > h+8.0f) return;
        const auto marker = [&](float radius, const StudioColor& tint) {
            if (type == 0u) {
                FillRgbaRect(rgba,w,h,x-radius,y-radius,x+radius+1.0f,y+radius+1.0f,tint);
                return;
            }
            for (int row=-static_cast<int>(radius);row<=static_cast<int>(radius);++row) {
                const float offset=static_cast<float>(row);
                const float width=type==4u ? radius-std::abs(offset)
                    : std::floor(std::sqrt(std::max(0.0f,radius*radius-offset*offset)));
                FillRgbaRect(rgba,w,h,x-width,y+offset,x+width+1.0f,y+offset+1.0f,tint);
            }
        };
        marker(r+1.0f,border);
        marker(r,color);
    };
    const bool isLocked = motionLockedNodes_.count(node) != 0u;
    if (!mesh.empty()) {
        const auto triangles=motionEditor_.GetImageMeshTriangles(node);
        const auto& g=motionPointPointer_;
        const auto selected=[&](std::size_t i) { return g.node==node && g.path==0 && g.vertex==i; };
        const auto position=[&](std::size_t i) {
            return selected(i) && g.dragging && motionToolId_=="points" ? toPixel(g.pending.x,g.pending.y) :
                toPixel(mesh[i].x,mesh[i].y);
        };
        const float lim=4.0f*static_cast<float>((std::max)(w,h));
        const auto bound=[lim](float v) { return std::clamp(v,-lim,lim); };
        for (std::size_t i=0;i+2<triangles.size();i+=3) {
            for (std::size_t j=0;j<3;++j) {
                const auto a=triangles[i+j],b=triangles[i+(j+1)%3];
                if (a>=mesh.size() || b>=mesh.size()) continue;
                const auto [x,y]=position(a); const auto [u,v]=position(b);
                if (std::isfinite(x) && std::isfinite(y) && std::isfinite(u) && std::isfinite(v))
                    DrawRgbaLine(rgba,w,h,bound(x),bound(y),bound(u),bound(v),isLocked?locked:idle,1);
            }
        }
        if (motionToolId_=="weight" && g.node==node && !g.brushSamples.empty()) {
            const StudioColor brush=g.brushDelta>0.0f ? StudioColor{1.0f,0.64f,0.25f,0.9f}
                : StudioColor{0.35f,0.80f,1.0f,0.9f};
            for (std::size_t i=1;i<g.brushSamples.size();++i) {
                const auto [x,y]=toPixel(g.brushSamples[i-1].x,g.brushSamples[i-1].y);
                const auto [u,v]=toPixel(g.brushSamples[i].x,g.brushSamples[i].y);
                if (std::isfinite(x) && std::isfinite(y) && std::isfinite(u) && std::isfinite(v))
                    DrawRgbaLine(rgba,w,h,bound(x),bound(y),bound(u),bound(v),brush,1);
            }
            const auto& end=g.brushSamples.back();
            const auto [x,y]=toPixel(end.x,end.y);
            if (std::isfinite(x) && std::isfinite(y)) dot(x,y,4.0f,brush,4);
        }
        for (std::uint32_t i=0;i<mesh.size();++i) {
            const auto [x,y]=position(i);
            if (!std::isfinite(x) || !std::isfinite(y)) continue;
            auto color=isLocked ? locked : (selected(i)?hot:idle);
            if (motionToolId_=="weight") {
                const auto weights=motionEditor_.GetImageMeshVertexWeights(node,0,i);
                const auto slot=static_cast<std::size_t>((std::max)(g.part,0));
                if (slot<weights.size()) {
                    const float value=weights[slot].weight;
                    color={0.20f+0.78f*value,0.35f+0.15f*value,0.86f-0.68f*value,1.0f};
                } else color=locked;
            }
            dot(x,y,selected(i)?5.0f:3.0f,color,4);
        }
        return;
    }
    for (const auto& rest : points) {
        const bool active = motionPointPointer_.node == node && motionPointPointer_.path == rest.path_index &&
            motionPointPointer_.vertex == rest.vertex_index;
        const auto& pt = active && motionPointPointer_.animated && motionPointPointer_.dragging
            ? motionPointPointer_.pending : rest;
        const auto [x,y] = toPixel(pt.x, pt.y);
        if (motionToolId_ == "weight") {
            const auto weights = motionEditor_.GetVectorVertexWeights(node,pt.path_index,pt.vertex_index);
            const auto palette = static_cast<std::size_t>((std::max)(motionPointPointer_.part,0));
            if (palette < weights.size()) {
                const auto value = weights[palette].weight;
                const StudioColor tint{0.20f+0.78f*value,0.35f+0.15f*value,0.86f-0.68f*value,1.0f};
                dot(x,y,active ? 5.0f : 3.0f,tint,4u);
            } else dot(x,y,active ? 5.0f : 3.0f,locked,4u);
            continue;
        }
        if (active && !isLocked) {
            const float lim = static_cast<float>(std::max(w,h))*4.0f;
            const auto bound = [lim](float v) { return std::clamp(v,-lim,lim); };
            for (const int k : {1,2}) {
                if (!HasVectorPointHandle(pt,k)) continue;
                const auto [hx,hy] = toPixel(pt.x+(k==1 ? pt.in_x : pt.out_x), pt.y+(k==1 ? pt.in_y : pt.out_y));
                DrawRgbaLine(rgba, w, h, bound(x), bound(y), bound(hx), bound(hy), idle, 1);
                dot(hx,hy,2.0f,hot);
            }
        }
        dot(x,y,active ? 4.0f : 3.0f,isLocked ? locked : (active ? hot : idle),pt.flags & 7u);
    }
}
