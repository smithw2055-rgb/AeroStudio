namespace {
using namespace aero::motion;

std::size_t FindAuthoringMesh(const MotionDocumentView& doc, std::uint32_t art, std::uint32_t node,
    std::uint32_t ordinal) {
    if (art >= doc.artboards.size()) return doc.meshes.size();
    const auto range = doc.artboards[art].nodesRange;
    if (node >= range.count || doc.nodes[range.offset+node].kind != MotionNodeKind::ImageMesh)
        return doc.meshes.size();
    for (std::size_t i=0; i<doc.meshes.size(); ++i)
        if (doc.meshes[i].ownerNodeIdx == range.offset+node && ordinal-- == 0u) return i;
    return doc.meshes.size();
}

std::map<std::uint16_t, double> ReadMeshInfluences(const MotionMeshVertexDef& v, std::size_t paletteSize) {
    std::map<std::uint16_t,double> result;
    double sum=0.0;
    for (unsigned j=0; j<4; ++j) {
        if (!v.boneWeight[j] || v.boneIdx[j]>=paletteSize) continue;
        result[v.boneIdx[j]]+=v.boneWeight[j];
        sum+=v.boneWeight[j];
    }
    if (sum==0.0) result[0]=1.0;
    else for (auto& pair : result) pair.second/=sum;
    return result;
}

void QuantizeMeshInfluences(MotionMeshVertexDef& v,
    std::map<std::uint16_t,double> values, std::uint16_t selected=0u, int selectedByte=-1) {
    if (selectedByte>=0) values.erase(selected);
    std::vector<std::pair<std::uint16_t,double>> ordered(values.begin(),values.end());
    std::sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& b) {
        return a.second == b.second ? a.first < b.first : a.second > b.second;
    });
    const std::size_t limit = selectedByte>0 ? 3u : 4u;
    if (ordered.size()>limit) ordered.resize(limit);
    if (ordered.empty()) ordered.emplace_back(selected==0u && selectedByte>=0 ? 1u : 0u,1.0);
    double total=0.0;
    for (const auto& e : ordered) total+=e.second;
    for (unsigned i=0;i<4;++i) { v.boneIdx[i]=0; v.boneWeight[i]=0; }
    unsigned out=0;
    const auto pack=[&](std::uint16_t slot, int n) {
        if (n<=0) return;
        v.boneIdx[out]=slot;
        v.boneWeight[out++]=static_cast<std::uint8_t>(n);
    };
    if (selectedByte>0) pack(selected,selectedByte);
    const int available=255-(std::max)(0,selectedByte);
    int assigned=0;
    double cumulative=0.0;
    for (std::size_t i=0;i<ordered.size();++i) {
        cumulative+=ordered[i].second;
        const int next=i+1==ordered.size() ? available :
            std::clamp(static_cast<int>(std::lround(available*cumulative/total)),assigned,available);
        pack(ordered[i].first,next-assigned);
        assigned=next;
    }
}

bool EditMeshInfluence(MotionMeshVertexDef& v, std::size_t paletteSize, std::uint16_t slot, float weight) {
    auto influences=ReadMeshInfluences(v,paletteSize);
    const int target=static_cast<int>(std::lround(255.0f*weight));
    if (std::lround(influences[slot]*255.0)==target) return false;
    influences.erase(slot);
    QuantizeMeshInfluences(v,std::move(influences),slot,target);
    return true;
}

bool BuildAuthoringMeshEdit(const MotionDocumentView& doc, std::size_t mesh,
    const std::vector<MotionMeshVertexDef>& vertices, const std::vector<std::uint16_t>* indices,
    std::vector<std::uint8_t>& after) {
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc,builder);
    auto& def=builder.meshes[mesh];
    def.verticesRange={static_cast<std::uint32_t>(builder.meshVertices.size()),static_cast<std::uint32_t>(vertices.size())};
    builder.meshVertices.insert(builder.meshVertices.end(),vertices.begin(),vertices.end());
    std::vector<Range32*> refs;
    for (auto& m : builder.meshes) refs.push_back(&m.verticesRange);
    if (!CompactSkinAuthoringPool(builder.meshVertices,refs)) return false;
    if (indices) {
        def.indicesRange={static_cast<std::uint32_t>(builder.meshIndices.size()),static_cast<std::uint32_t>(indices->size())};
        builder.meshIndices.insert(builder.meshIndices.end(),indices->begin(),indices->end());
        refs.clear();
        for (auto& m : builder.meshes) refs.push_back(&m.indicesRange);
        if (!CompactSkinAuthoringPool(builder.meshIndices,refs)) return false;
    }
    return builder.BuildAmobBytes(after,nullptr);
}

float MeshTriangleArea(float ax,float ay,float bx,float by,float cx,float cy) {
    return (bx-ax)*(cy-ay)-(by-ay)*(cx-ax);
}
} // namespace

std::vector<MotionAuthoringController::MotionMeshPoint> MotionAuthoringController::GetImageMeshPoints(
    std::uint32_t nodeIndex,std::uint32_t meshIndex) const {
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView()) return {};
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),nodeIndex,meshIndex);
    if (at>=doc.meshes.size()) return {};
    const auto r=doc.meshes[at].verticesRange;
    std::vector<MotionMeshPoint> result;
    result.reserve(r.count);
    for (const auto& v : doc.meshVertices.subspan(r.offset,r.count)) result.push_back({v.x,v.y,v.u,v.v});
    return result;
}

std::vector<std::uint16_t> MotionAuthoringController::GetImageMeshTriangles(
    std::uint32_t nodeIndex,std::uint32_t meshIndex) const {
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView()) return {};
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),nodeIndex,meshIndex);
    if (at>=doc.meshes.size()) return {};
    const auto r=doc.meshes[at].indicesRange;
    const auto indices=doc.meshIndices.subspan(r.offset,r.count);
    return {indices.begin(),indices.end()};
}

bool MotionAuthoringController::SubdivideImageMeshTriangle(
    std::uint32_t nodeIndex,std::uint32_t meshIndex,std::uint32_t triangleIndex) {
    return InsertImageMeshFacePoint(nodeIndex,meshIndex,triangleIndex,1.0f/3.0f,1.0f/3.0f);
}

bool MotionAuthoringController::InsertImageMeshFacePoint(std::uint32_t nodeIndex,std::uint32_t meshIndex,
    std::uint32_t triangleIndex,float barycentricB,float barycentricC) {
    const double weights[]={1.0-double(barycentricB)-barycentricC,barycentricB,barycentricC};
    for (const auto weight : weights) if (!std::isfinite(weight) || weight<=0.001) return false;
    if (liveDragActive_ || !loaded_ || IsAnim2d() || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),nodeIndex,meshIndex);
    if (at>=doc.meshes.size()) return false;
    const auto& mesh=doc.meshes[at];
    const auto vertexSpan=doc.meshVertices.subspan(mesh.verticesRange.offset,mesh.verticesRange.count);
    const auto indexSpan=doc.meshIndices.subspan(mesh.indicesRange.offset,mesh.indicesRange.count);
    if (vertexSpan.size()>65535u || indexSpan.size()%3u || triangleIndex>=indexSpan.size()/3u) return false;
    const auto i=static_cast<std::size_t>(triangleIndex)*3u;
    const auto a=indexSpan[i], b=indexSpan[i+1], c=indexSpan[i+2];
    if (a>=vertexSpan.size() || b>=vertexSpan.size() || c>=vertexSpan.size()) return false;
    const auto& p=vertexSpan[a]; const auto& q=vertexSpan[b]; const auto& r=vertexSpan[c];
    const float area=MeshTriangleArea(p.x,p.y,q.x,q.y,r.x,r.y);
    if (!std::isfinite(area) || std::fabs(area)<1e-8f) return false;
    const auto mix=[&](float x,float y,float z) {
        return static_cast<float>(weights[0]*x+weights[1]*y+weights[2]*z);
    };
    MotionMeshVertexDef center{};
    center.x=mix(p.x,q.x,r.x); center.y=mix(p.y,q.y,r.y);
    center.u=mix(p.u,q.u,r.u); center.v=mix(p.v,q.v,r.v);
    if (!std::isfinite(center.x) || !std::isfinite(center.y) ||
        !std::isfinite(center.u) || !std::isfinite(center.v)) return false;
    for (float face : {MeshTriangleArea(p.x,p.y,q.x,q.y,center.x,center.y),
        MeshTriangleArea(q.x,q.y,r.x,r.y,center.x,center.y),
        MeshTriangleArea(r.x,r.y,p.x,p.y,center.x,center.y)})
        if (!std::isfinite(face) || std::fabs(face)<1e-8f || (face>0)!=(area>0)) return false;
    if (mesh.skinBonesRange.count>0) {
        std::map<std::uint16_t,double> blend;
        unsigned k=0;
        for (auto iVertex : {a,b,c}) {
            for (const auto& pair : ReadMeshInfluences(vertexSpan[iVertex],mesh.skinBonesRange.count))
                blend[pair.first]+=pair.second*weights[k];
            ++k;
        }
        QuantizeMeshInfluences(center,std::move(blend));
    }
    std::vector<MotionMeshVertexDef> vertices(vertexSpan.begin(),vertexSpan.end());
    const auto n=static_cast<std::uint16_t>(vertices.size());
    vertices.push_back(center);
    std::vector<std::uint16_t> indices(indexSpan.begin(),indexSpan.end());
    indices[i+2]=n;
    indices.insert(indices.end(),{b,c,n,c,a,n});
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !BuildAuthoringMeshEdit(doc,at,vertices,&indices,after)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    return CommitAmobSnapshotChange("Subdivide Image Mesh Triangle",std::move(before),std::move(after));
}

bool MotionAuthoringController::SetImageMeshPoint(std::uint32_t nodeIndex,std::uint32_t meshIndex,
    std::uint32_t vertexIndex,float x,float y) {
    if (!std::isfinite(x) || !std::isfinite(y) || liveDragActive_ || !loaded_ || IsAnim2d() || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),nodeIndex,meshIndex);
    if (at>=doc.meshes.size()) return false;
    const auto& mesh=doc.meshes[at];
    const auto r=mesh.verticesRange;
    if (vertexIndex>=r.count) return false;
    const auto verts=doc.meshVertices.subspan(r.offset,r.count);
    if (verts[vertexIndex].x==x && verts[vertexIndex].y==y) return true;
    const auto idx=doc.meshIndices.subspan(mesh.indicesRange.offset,mesh.indicesRange.count);
    for (std::size_t i=0; i+2<idx.size(); i+=3) {
        const auto a=idx[i], b=idx[i+1], c=idx[i+2];
        if (a>=verts.size() || b>=verts.size() || c>=verts.size()) return false;
        if (a!=vertexIndex && b!=vertexIndex && c!=vertexIndex) continue;
        const auto& p=verts[a]; const auto& q=verts[b]; const auto& s=verts[c];
        const float old=MeshTriangleArea(p.x,p.y,q.x,q.y,s.x,s.y);
        const float next=MeshTriangleArea(a==vertexIndex?x:p.x,a==vertexIndex?y:p.y,
            b==vertexIndex?x:q.x,b==vertexIndex?y:q.y,c==vertexIndex?x:s.x,c==vertexIndex?y:s.y);
        if (!std::isfinite(next) || std::fabs(next)<1e-8f || (old!=0.0f && (old>0.0f)!=(next>0.0f))) return false;
    }
    std::vector<MotionMeshVertexDef> vertices(verts.begin(),verts.end());
    vertices[vertexIndex].x=x; vertices[vertexIndex].y=y;
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !BuildAuthoringMeshEdit(doc,at,vertices,nullptr,after)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    return CommitAmobSnapshotChange("Move Image Mesh Vertex",std::move(before),std::move(after));
}

std::vector<MotionAuthoringController::MotionVertexWeight> MotionAuthoringController::GetImageMeshVertexWeights(
    std::uint32_t nodeIndex,std::uint32_t meshIndex,std::uint32_t vertexIndex) const {
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView()) return {};
    const auto& doc=cachedDocOwner_.View();
    const auto art=ActiveArtboardIndex();
    const auto at=FindAuthoringMesh(doc,art,nodeIndex,meshIndex);
    if (at>=doc.meshes.size()) return {};
    const auto& mesh=doc.meshes[at];
    if (vertexIndex>=mesh.verticesRange.count || mesh.skinBonesRange.count<2u) return {};
    const auto nodes=doc.artboards[art].nodesRange;
    const auto palette=doc.skinBones.subspan(mesh.skinBonesRange.offset,mesh.skinBonesRange.count);
    const auto values=ReadMeshInfluences(doc.meshVertices[mesh.verticesRange.offset+vertexIndex],palette.size());
    std::vector<MotionVertexWeight> result;
    for (std::uint32_t i=0;i<palette.size();++i) {
        const auto global=palette[i].boneNodeIdx;
        const auto found=values.find(static_cast<std::uint16_t>(i));
        result.push_back({i, global>=nodes.offset && global-nodes.offset<nodes.count ? global-nodes.offset : MOTION_EDITOR_INVALID_INDEX,
            found!=values.end()?static_cast<float>(found->second):0.0f});
    }
    return result;
}

bool MotionAuthoringController::SetImageMeshVertexWeight(std::uint32_t nodeIndex,std::uint32_t meshIndex,
    std::uint32_t vertexIndex,std::uint32_t paletteIndex,float weight) {
    if (liveDragActive_ || !std::isfinite(weight) || weight<0.0f || weight>1.0f || paletteIndex>65535u) return false;
    const auto weights=GetImageMeshVertexWeights(nodeIndex,meshIndex,vertexIndex);
    if (paletteIndex>=weights.size() || (paletteIndex && weights[paletteIndex].boneNodeIndex==MOTION_EDITOR_INVALID_INDEX))
        return false;
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),nodeIndex,meshIndex);
    const auto r=doc.meshes[at].verticesRange;
    const auto verts=doc.meshVertices.subspan(r.offset,r.count);
    std::vector<MotionMeshVertexDef> vertices(verts.begin(),verts.end());
    if (!EditMeshInfluence(vertices[vertexIndex],weights.size(),static_cast<std::uint16_t>(paletteIndex),weight)) return true;
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !BuildAuthoringMeshEdit(doc,at,vertices,nullptr,after)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    return CommitAmobSnapshotChange("Set Image Mesh Vertex Weight",std::move(before),std::move(after));
}

bool MotionAuthoringController::BrushImageMeshWeights(std::uint32_t nodeIndex,std::uint32_t meshIndex,
    std::uint32_t paletteIndex,float x,float y,float radius,float delta) {
    return BrushImageMeshWeightStroke(nodeIndex,meshIndex,paletteIndex,{{x,y,0.0f,0.0f}},radius,delta);
}

bool MotionAuthoringController::BrushImageMeshWeightStroke(std::uint32_t nodeIndex,std::uint32_t meshIndex,
    std::uint32_t paletteIndex,const std::vector<MotionMeshPoint>& samples,float radius,float delta) {
    if (liveDragActive_ || samples.empty() || !std::isfinite(radius) || !std::isfinite(delta) ||
        radius<=0.0f || std::fabs(delta)>1.0f || paletteIndex>65535u) return false;
    for (const auto& p : samples) if (!std::isfinite(p.x) || !std::isfinite(p.y)) return false;
    const auto weights=GetImageMeshVertexWeights(nodeIndex,meshIndex,0);
    if (paletteIndex>=weights.size() || (paletteIndex && weights[paletteIndex].boneNodeIndex==MOTION_EDITOR_INVALID_INDEX))
        return false;
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),nodeIndex,meshIndex);
    const auto r=doc.meshes[at].verticesRange;
    const auto verts=doc.meshVertices.subspan(r.offset,r.count);
    std::vector<MotionMeshVertexDef> vertices(verts.begin(),verts.end());
    bool changed=false;
    const auto slot=static_cast<std::uint16_t>(paletteIndex);
    for (auto& v : vertices) {
        // Use continuous segment distance, not event count: pressure stays
        // deterministic at different pointer sampling rates.
        double best=double(radius)*radius;
        for (std::size_t i=0;i<samples.size();++i) {
            const auto& a=samples[i?i-1u:0u]; const auto& b=samples[i];
            const double ux=double(b.x)-a.x, uy=double(b.y)-a.y;
            const double vx=double(v.x)-a.x, vy=double(v.y)-a.y;
            const double length=ux*ux+uy*uy;
            const double t=length>0.0?std::clamp((ux*vx+uy*vy)/length,0.0,1.0):0.0;
            const double dx=vx-t*ux, dy=vy-t*uy;
            best=(std::min)(best,dx*dx+dy*dy);
        }
        const float distance=static_cast<float>(std::sqrt(best));
        if (!(distance<radius)) continue;
        const auto current=ReadMeshInfluences(v,weights.size());
        const auto found=current.find(slot);
        const float old=found!=current.end()?static_cast<float>(found->second):0.0f;
        const float next=std::clamp(old+delta*(1.0f-distance/radius),0.0f,1.0f);
        changed=EditMeshInfluence(v,weights.size(),slot,next) || changed;
    }
    if (!changed) return true;
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !BuildAuthoringMeshEdit(doc,at,vertices,nullptr,after)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    return CommitAmobSnapshotChange("Brush Image Mesh Weights",std::move(before),std::move(after));
}

bool MotionAuthoringController::RemoveImageMeshInteriorPoint(
    std::uint32_t nodeIndex,std::uint32_t meshIndex,std::uint32_t vertexIndex) {
    if (liveDragActive_ || !loaded_ || IsAnim2d() || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),nodeIndex,meshIndex);
    if (at>=doc.meshes.size()) return false;
    const auto& mesh=doc.meshes[at];
    const auto vertices=doc.meshVertices.subspan(mesh.verticesRange.offset,mesh.verticesRange.count);
    const auto indices=doc.meshIndices.subspan(mesh.indicesRange.offset,mesh.indicesRange.count);
    if (vertexIndex>=vertices.size() || indices.size()%3u) return false;
    std::map<std::uint16_t,std::uint16_t> ring;
    std::vector<std::uint16_t> remaining;
    remaining.reserve(indices.size());
    float signedFan=0.0f;
    for (std::size_t i=0;i<indices.size();i+=3) {
        std::uint16_t t[3]={indices[i],indices[i+1],indices[i+2]};
        if (t[0]>=vertices.size() || t[1]>=vertices.size() || t[2]>=vertices.size()) return false;
        unsigned k=0u;
        while (k<3u && t[k]!=vertexIndex) ++k;
        if (k==3u) { remaining.insert(remaining.end(),t,t+3); continue; }
        const auto a=t[(k+1u)%3u], b=t[(k+2u)%3u];
        if (a==b || a==vertexIndex || b==vertexIndex || !ring.emplace(a,b).second) return false;
        const auto& p=vertices[vertexIndex]; const auto& q=vertices[a]; const auto& r=vertices[b];
        const float area=MeshTriangleArea(p.x,p.y,q.x,q.y,r.x,r.y);
        if (!std::isfinite(area) || std::fabs(area)<1e-8f || (signedFan!=0.0f && (signedFan>0)!=(area>0))) return false;
        signedFan+=area;
    }
    if (ring.size()!=3u) return false;
    const auto a=ring.begin()->first, b=ring.begin()->second;
    if (!ring.count(b)) return false;
    const auto c=ring.at(b);
    if (c==a || c==b || !ring.count(c) || ring.at(c)!=a) return false;
    const auto& p=vertices[a]; const auto& q=vertices[b]; const auto& r=vertices[c];
    const float area=MeshTriangleArea(p.x,p.y,q.x,q.y,r.x,r.y);
    if (!std::isfinite(area) || std::fabs(area)<1e-8f || (area>0)!=(signedFan>0)) return false;
    // Reject a duplicate cap or any non-manifold or wrong-facing edge.
    for (const auto& e : ring) {
        unsigned reverse=0;
        for (std::size_t i=0;i<remaining.size();i+=3) {
            unsigned onRing=0u;
            for (unsigned j=0;j<3;++j) {
                const auto from=remaining[i+j], to=remaining[i+(j+1u)%3u];
                if (ring.count(from)) ++onRing;
                if (from==e.first && to==e.second) return false;
                if (from==e.second && to==e.first && ++reverse>1u) return false;
            }
            if (onRing==3u) return false;
        }
    }
    remaining.insert(remaining.end(),{a,b,c});
    for (auto& idx : remaining) if (idx>vertexIndex) --idx;
    std::vector<MotionMeshVertexDef> normalized(vertices.begin(),vertices.end());
    normalized.erase(normalized.begin()+vertexIndex);
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !BuildAuthoringMeshEdit(doc,at,normalized,&remaining,after)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    return CommitAmobSnapshotChange("Remove Interior Image Mesh Vertex",std::move(before),std::move(after));
}

bool MotionAuthoringController::AddImageMesh(std::uint32_t parentNodeIndex, std::string_view name,
    std::string_view texturePath, float x, float y, float width, float height,
    std::uint32_t* outNodeLocalIdx) {
    if (!loaded_ || IsAnim2d() || !session_ || liveDragActive_ || texturePath.empty() ||
        !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) || !std::isfinite(height) ||
        width<=0.01f || height<=0.01f) return false;
    const auto uri=std::filesystem::u8path(texturePath.begin(),texturePath.end());
    if (uri.has_root_path()) return false;
    for (const auto& part : uri) if (part==".." || part==".") return false;
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before)) return false;
    const std::string nameStr(name);
    std::uint32_t local=0;
    if (MotionEditor_AddNode(session_,parentNodeIndex,static_cast<std::uint8_t>(MotionNodeKind::ImageMesh),
        nameStr.c_str(),x,y,0.0f,&local)!=MOTION_EDITOR_OK) {
        (void)RestoreAmobSnapshot(before);
        return false;
    }
    InvalidateCachedDocView();
    if (!EnsureCachedDocView()) { (void)RestoreAmobSnapshot(before); return false; }
    const auto& doc=cachedDocOwner_.View();
    const auto art=ActiveArtboardIndex();
    const auto board=doc.artboards[art];
    const auto global=board.nodesRange.offset+local;
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc,builder);
    MotionMeshDef mesh{};
    mesh.ownerNodeIdx=global;
    mesh.imageAssetUri=builder.InternString(texturePath);
    mesh.verticesRange={static_cast<std::uint32_t>(builder.meshVertices.size()),4u};
    mesh.indicesRange={static_cast<std::uint32_t>(builder.meshIndices.size()),6u};
    auto& order=builder.artboards[art].renderOrderRange;
    const auto oldOrder=doc.u32Indices.subspan(order.offset,order.count);
    order.offset=static_cast<std::uint32_t>(builder.u32Indices.size());
    ++order.count;
    builder.u32Indices.insert(builder.u32Indices.end(),oldOrder.begin(),oldOrder.end());
    builder.u32Indices.push_back(global);
    // Real rest-pose skinning when bones already exist. With no usable bones,
    // an empty palette yields an ordinary textured mesh (not fake weights).
    std::vector<MotionMat2D> matrices;
    std::vector<AutoSkinBone> bones;
    aero::Matrix2D meshWorld{};
    if (ComputeNodeWorldMatrices(matrices) && local<matrices.size()) {
        meshWorld=SkinAuthoringMatrix(matrices[local]);
        const auto nodes=doc.nodes.subspan(board.nodesRange.offset,board.nodesRange.count);
        for (std::uint32_t i=0;i<nodes.size() && i<matrices.size() && bones.size()<255u;++i) {
            if (nodes[i].kind!=MotionNodeKind::Bone) continue;
            const auto world=SkinAuthoringMatrix(matrices[i]);
            if (!IsFiniteSkinMatrix(world) || std::fabs(world.m00*world.m11-world.m01*world.m10)<1e-6f) continue;
            aero::Matrix2D inverse{};
            if (!world.TryInvert(inverse)) continue;
            const auto bind=aero::Matrix2D::Multiply(inverse,meshWorld);
            if (!IsFiniteSkinMatrix(bind)) continue;
            const auto end=world.TransformPoint({nodes[i].boneLength,0.0f});
            if (!std::isfinite(end.x) || !std::isfinite(end.y)) continue;
            AutoSkinBone b;
            b.index=board.nodesRange.offset+i; b.start={world.tx,world.ty}; b.end=end;
            b.inverseRest=inverse; b.slot=static_cast<std::uint8_t>(bones.size()+1u);
            bones.push_back(b);
        }
    }
    if (!bones.empty()) {
        mesh.skinBonesRange={static_cast<std::uint32_t>(builder.skinBones.size()),static_cast<std::uint32_t>(bones.size()+1u)};
        MotionSkinBoneDef localSkin{};
        localSkin.boneNodeIdx=kMotionInvalidIndex;
        builder.skinBones.push_back(localSkin);
        for (const auto& bone : bones) {
            const auto bind=aero::Matrix2D::Multiply(bone.inverseRest,meshWorld);
            builder.skinBones.push_back({bone.index,0u,{bind.m00,bind.m01,bind.m10,bind.m11,bind.tx,bind.ty}});
        }
    }
    for (unsigned i=0;i<4;++i) {
        MotionMeshVertexDef v{};
        v.u=(i==1u || i==2u)?1.0f:0.0f; v.v=i>=2u?1.0f:0.0f;
        v.x=(v.u-0.5f)*width; v.y=(v.v-0.5f)*height;
        if (!bones.empty()) {
            const auto world=meshWorld.TransformPoint({v.x,v.y});
            const AutoSkinBone* first=nullptr;
            const AutoSkinBone* second=nullptr;
            double d0=0.0,d1=0.0;
            for (const auto& bone : bones) {
                const double d=bone.DistanceSquared(world);
                if (!first || d<d0) { second=first; d1=d0; first=&bone; d0=d; }
                else if (!second || d<d1) { second=&bone; d1=d; }
            }
            v.boneIdx[0]=first->slot;
            if (second) {
                v.boneIdx[1]=second->slot;
                v.boneWeight[0]=static_cast<std::uint8_t>(d0+d1<1e-12 ? 128u :
                    std::lround(255.0*std::sqrt(d1)/(std::sqrt(d0)+std::sqrt(d1))));
                v.boneWeight[1]=static_cast<std::uint8_t>(255u-v.boneWeight[0]);
            }
        }
        builder.meshVertices.push_back(v);
    }
    builder.meshIndices.insert(builder.meshIndices.end(),{0u,1u,2u,0u,2u,3u});
    builder.meshes.push_back(mesh);
    if (!builder.BuildAmobBytes(after,nullptr) || !RestoreAmobSnapshot(after)) {
        (void)RestoreAmobSnapshot(before);
        return false;
    }
    if (!CommitAmobSnapshotChange("Add Textured Image Mesh",std::move(before),std::move(after))) return false;
    (void)SelectNode(local);
    if (outNodeLocalIdx) *outNodeLocalIdx=local;
    return true;
}


bool MotionAuthoringController::SplitImageMeshEdge(std::uint32_t node,std::uint32_t meshIndex,
    std::uint32_t a,std::uint32_t b,float t,std::uint32_t* outVertex) {
    if (!std::isfinite(t) || t<=0.001f || t>=0.999f || a==b || liveDragActive_ || !loaded_ ||
        IsAnim2d() || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),node,meshIndex);
    if (at>=doc.meshes.size()) return false;
    const auto& def=doc.meshes[at];
    const auto points=doc.meshVertices.subspan(def.verticesRange.offset,def.verticesRange.count);
    const auto indices=doc.meshIndices.subspan(def.indicesRange.offset,def.indicesRange.count);
    if (a>=points.size() || b>=points.size() || points.size()>65535u || indices.size()%3u) return false;
    const auto blend=[t](float x,float y){return static_cast<float>(double(x)*(1.0-double(t))+double(y)*double(t));};
    const auto& av=points[a]; const auto& bv=points[b];
    MotionMeshVertexDef n{};
    n.x=blend(av.x,bv.x); n.y=blend(av.y,bv.y); n.u=blend(av.u,bv.u); n.v=blend(av.v,bv.v);
    if (!std::isfinite(n.x) || !std::isfinite(n.y) || !std::isfinite(n.u) || !std::isfinite(n.v)) return false;
    if (def.skinBonesRange.count) {
        std::map<std::uint16_t,double> weights;
        for (const auto& e : ReadMeshInfluences(av,def.skinBonesRange.count)) weights[e.first]+=(1.0-double(t))*e.second;
        for (const auto& e : ReadMeshInfluences(bv,def.skinBonesRange.count)) weights[e.first]+=double(t)*e.second;
        QuantizeMeshInfluences(n,std::move(weights));
    }
    const auto inserted=static_cast<std::uint16_t>(points.size());
    std::vector<std::uint16_t> result;
    result.reserve(indices.size()+6u);
    bool forward=false, backward=false;
    for (std::size_t i=0;i<indices.size();i+=3) {
        const std::uint16_t v[3]={indices[i],indices[i+1],indices[i+2]};
        if (v[0]>=points.size() || v[1]>=points.size() || v[2]>=points.size()) return false;
        bool split=false;
        for (unsigned j=0;j<3;++j) {
            const auto from=v[j],to=v[(j+1u)%3u],third=v[(j+2u)%3u];
            if (!((from==a && to==b) || (from==b && to==a))) continue;
            auto& seen=from==a?forward:backward;
            if (seen || third==a || third==b) return false;
            seen=true;
            const auto& f=points[from]; const auto& g=points[to]; const auto& c=points[third];
            const float old=MeshTriangleArea(f.x,f.y,g.x,g.y,c.x,c.y);
            const float next0=MeshTriangleArea(f.x,f.y,n.x,n.y,c.x,c.y);
            const float next1=MeshTriangleArea(n.x,n.y,g.x,g.y,c.x,c.y);
            if (!std::isfinite(old) || !std::isfinite(next0) || !std::isfinite(next1) ||
                std::fabs(next0)<1e-8f || std::fabs(next1)<1e-8f || (old>0)!=(next0>0) || (old>0)!=(next1>0)) return false;
            result.insert(result.end(),{from,inserted,third,inserted,to,third});
            split=true;
            break;
        }
        if (!split) result.insert(result.end(),v,v+3u);
    }
    if (!forward && !backward) return false;
    std::vector<MotionMeshVertexDef> vertices(points.begin(),points.end());
    vertices.push_back(n);
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !BuildAuthoringMeshEdit(doc,at,vertices,&result,after)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    if (!CommitAmobSnapshotChange("Split Image Mesh Edge",std::move(before),std::move(after))) return false;
    if (outVertex) *outVertex=inserted;
    return true;
}

bool MotionAuthoringController::RemoveImageMeshBoundaryPoint(std::uint32_t node,std::uint32_t meshIndex,
    std::uint32_t vertex) {
    if (liveDragActive_ || !loaded_ || IsAnim2d() || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),node,meshIndex);
    if (at>=doc.meshes.size()) return false;
    const auto& def=doc.meshes[at];
    const auto p=doc.meshVertices.subspan(def.verticesRange.offset,def.verticesRange.count);
    const auto indices=doc.meshIndices.subspan(def.indicesRange.offset,def.indicesRange.count);
    if (vertex>=p.size() || indices.size()%3u) return false;
    std::vector<std::pair<std::uint16_t,std::uint16_t>> ring;
    std::vector<std::uint16_t> result;
    result.reserve(indices.size());
    for (std::size_t i=0;i<indices.size();i+=3) {
        const std::uint16_t v[3]={indices[i],indices[i+1],indices[i+2]};
        if (v[0]>=p.size() || v[1]>=p.size() || v[2]>=p.size() ||
            v[0]==v[1] || v[1]==v[2] || v[2]==v[0]) return false;
        unsigned j=0u;
        while (j<3u && v[j]!=vertex) ++j;
        if (j==3u) result.insert(result.end(),v,v+3u);
        else ring.emplace_back(v[(j+1u)%3u],v[(j+2u)%3u]);
    }
    if (ring.size()!=2u) return false;
    if (ring[0].second!=ring[1].first) std::swap(ring[0],ring[1]);
    if (ring[0].second!=ring[1].first) return false;
    const auto b=ring[0].first, c=ring[0].second, a=ring[1].second;
    if (a==b || b==c || c==a) return false;
    // Only an affine edge insertion may be collapsed: retain the boundary
    // silhouette and preserve its UV parameterization.
    const double dx=double(p[b].x)-p[a].x, dy=double(p[b].y)-p[a].y;
    const double length=dx*dx+dy*dy;
    if (!(length>1e-12) || !std::isfinite(length)) return false;
    const double t=((double(p[vertex].x)-p[a].x)*dx+(double(p[vertex].y)-p[a].y)*dy)/length;
    if (!(t>0.001 && t<0.999)) return false;
    const double ex=double(p[vertex].x)-p[a].x-t*dx, ey=double(p[vertex].y)-p[a].y-t*dy;
    if (!(ex*ex+ey*ey<=length*1e-10) ||
        !(std::fabs(double(p[vertex].u)-(p[a].u+(double(p[b].u)-p[a].u)*t))<=1e-5) ||
        !(std::fabs(double(p[vertex].v)-(p[a].v+(double(p[b].v)-p[a].v)*t))<=1e-5)) return false;
    const float area=MeshTriangleArea(p[a].x,p[a].y,p[b].x,p[b].y,p[c].x,p[c].y);
    if (!std::isfinite(area) || std::fabs(area)<1e-8f) return false;
    // The new boundary must not already exist elsewhere.
    unsigned reversedBC=0u,reversedCA=0u;
    for (std::size_t i=0;i<result.size();i+=3) for (unsigned j=0;j<3;++j) {
        const auto from=result[i+j],to=result[i+(j+1u)%3u];
        if ((from==a && to==b) || (from==b && to==a) || (from==b && to==c) || (from==c && to==a)) return false;
        if (from==c && to==b && ++reversedBC>1u) return false;
        if (from==a && to==c && ++reversedCA>1u) return false;
    }
    result.insert(result.end(),{a,b,c});
    for (auto& idx : result) if (idx>vertex) --idx;
    std::vector<MotionMeshVertexDef> vertices(p.begin(),p.end());
    vertices.erase(vertices.begin()+vertex);
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !BuildAuthoringMeshEdit(doc,at,vertices,&result,after)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    return CommitAmobSnapshotChange("Remove Boundary Image Mesh Vertex",std::move(before),std::move(after));
}


bool MotionAuthoringController::RemoveAndRetriangulateImageMeshVertex(
    std::uint32_t node,std::uint32_t meshIndex,std::uint32_t vertex) {
    if (liveDragActive_ || !loaded_ || IsAnim2d() || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),node,meshIndex);
    if (at>=doc.meshes.size()) return false;
    const auto& m=doc.meshes[at];
    const auto p=doc.meshVertices.subspan(m.verticesRange.offset,m.verticesRange.count);
    const auto ids=doc.meshIndices.subspan(m.indicesRange.offset,m.indicesRange.count);
    if (vertex>=p.size() || ids.size()%3u) return false;
    using Id=std::uint16_t;
    using Edge=std::pair<Id,Id>;
    std::map<Id,Id> next,previous;
    std::map<Edge,unsigned> outside;
    std::vector<Id> updated;
    updated.reserve(ids.size());
    const auto orient=[](double ax,double ay,double bx,double by,double cx,double cy) {
        return (bx-ax)*(cy-ay)-(by-ay)*(cx-ax);
    };
    const auto xy=[&](Id a,Id b,Id c){return orient(p[a].x,p[a].y,p[b].x,p[b].y,p[c].x,p[c].y);};
    const auto uv=[&](Id a,Id b,Id c){return orient(p[a].u,p[a].v,p[b].u,p[b].v,p[c].u,p[c].v);};
    double sign=0.0, uvSign=0.0;
    bool checkUv=true;
    for (std::size_t i=0;i<ids.size();i+=3) {
        const Id a=ids[i],b=ids[i+1u],c=ids[i+2u];
        if (a>=p.size() || b>=p.size() || c>=p.size() || a==b || b==c || c==a) return false;
        if (a!=vertex && b!=vertex && c!=vertex) {
            updated.insert(updated.end(),{a,b,c});
            for (const Edge& e : {Edge{a,b},Edge{b,c},Edge{c,a}}) ++outside[e];
            continue;
        }
        const Id from=a==vertex?b:(b==vertex?c:a),to=a==vertex?c:(b==vertex?a:b);
        if (!next.emplace(from,to).second || !previous.emplace(to,from).second) return false;
        const double area=xy(a,b,c), tex=uv(a,b,c);
        if (!std::isfinite(area) || !std::isfinite(tex) || std::fabs(area)<1e-8 ||
            (sign!=0.0 && area*sign<=0.0)) return false;
        sign=area>0.0?1.0:-1.0;
        if (std::fabs(tex)<1e-10 || (uvSign!=0.0 && tex*uvSign<=0.0)) checkUv=false;
        else uvSign=tex>0.0?1.0:-1.0;
    }
    // Require one directed path (boundary vertex) or one closed ring (interior).
    // Bounding fan valence keeps interactive ear clipping and edge checks predictable.
    if (next.empty() || next.size()>256u) return false;
    auto start=next.begin()->first;
    unsigned heads=0u;
    for (const auto& e : next) if (!previous.count(e.first)) { start=e.first; ++heads; }
    if (heads>1u) return false;
    std::vector<Id> polygon{start};
    Id current=start;
    std::size_t used=0;
    for (;;) {
        const auto it=next.find(current);
        if (it==next.end()) break;
        current=it->second;
        if (++used>next.size()) return false;
        if (current==start) break;
        if (std::find(polygon.begin(),polygon.end(),current)!=polygon.end()) return false;
        polygon.push_back(current);
    }
    const bool boundary=heads==1u;
    if (used!=next.size() || (boundary==(current==start))) return false;
    const auto strictIntersection=[&](Id a,Id b,Id c,Id d) {
        const double ac=xy(a,b,c),ad=xy(a,b,d),ca=xy(c,d,a),cb=xy(c,d,b);
        const auto on=[&](Id x,Id y,Id z,double area) {
            return std::fabs(area)<1e-8 &&
                double(p[z].x)>=(std::min)(p[x].x,p[y].x) && double(p[z].x)<=(std::max)(p[x].x,p[y].x) &&
                double(p[z].y)>=(std::min)(p[x].y,p[y].y) && double(p[z].y)<=(std::max)(p[x].y,p[y].y);
        };
        return ((ac>0)!=(ad>0) && (ca>0)!=(cb>0)) ||
            on(a,b,c,ac) || on(a,b,d,ad) || on(c,d,a,ca) || on(c,d,b,cb);
    };
    if (boundary) {
        const auto a=polygon.back(),b=polygon.front();
        // Removing a convex corner shrinks the patch. Do not fill outside the
        // authored silhouette when a removed corner is concave.
        if (xy(a,static_cast<Id>(vertex),b)*sign<=1e-8 ||
            (polygon.size()>2u && (outside.count({a,b}) || outside.count({b,a})))) return false;
        const double mx=(double(p[a].x)+p[b].x)*0.5,my=(double(p[a].y)+p[b].y)*0.5;
        bool midpointInside=false;
        for (const auto& e : next) {
            const auto& s=p[e.first]; const auto& t=p[e.second]; const auto& r=p[vertex];
            const auto side=[&](const auto& u,const auto& v){return orient(u.x,u.y,v.x,v.y,mx,my)*sign;};
            midpointInside=midpointInside || (side(r,s)>=-1e-8 && side(s,t)>=-1e-8 && side(t,r)>=-1e-8);
        }
        if (!midpointInside) return false;
    }
    const auto n=polygon.size();
    for (std::size_t i=0;i<n;++i) for (std::size_t j=i+1;j<n;++j) {
        const auto a=polygon[i],b=polygon[(i+1u)%n],c=polygon[j],d=polygon[(j+1u)%n];
        if (a!=c && a!=d && b!=c && b!=d && strictIntersection(a,b,c,d)) return false;
    }
    // A lone corner face may be removed, but not the last face of a mesh.
    if (n==2u) {
        const auto shared=outside.find({polygon[1],polygon[0]});
        if (!boundary || shared==outside.end() || shared->second!=1u ||
            outside.count({polygon[0],polygon[1]})) return false;
    }
    std::map<Edge,bool> rim;
    for (std::size_t i=0;i<n && n>=3u;++i) {
        const Edge edge{polygon[i],polygon[(i+1u)%n]};
        const Edge rev{edge.second,edge.first};
        const auto adjacent=outside.find(rev);
        if (outside.count(edge) || (adjacent!=outside.end() && adjacent->second>1u)) return false;
        rim.emplace(edge,true);
    }
    while (polygon.size()>=3u) {
        bool ear=false;
        const auto count=polygon.size();
        for (std::size_t i=0;i<count;++i) {
            const auto a=polygon[(i+count-1u)%count],b=polygon[i],c=polygon[(i+1u)%count];
            if (xy(a,b,c)*sign<=1e-8 || (checkUv && uv(a,b,c)*uvSign<=1e-10)) continue;
            bool encloses=false;
            for (auto q:polygon) if (q!=a && q!=b && q!=c &&
                xy(a,b,q)*sign>=-1e-8 && xy(b,c,q)*sign>=-1e-8 && xy(c,a,q)*sign>=-1e-8) { encloses=true; break; }
            if (encloses) continue;
            bool edgeConflict=false;
            for (const Edge& e : {Edge{a,b},Edge{b,c},Edge{c,a}}) {
                if (rim.count(e)) continue;
                if (outside.count(e) || outside.count({e.second,e.first})) { edgeConflict=true; break; }
            }
            if (edgeConflict) continue;
            updated.insert(updated.end(),{a,b,c});
            polygon.erase(polygon.begin()+i);
            ear=true;
            break;
        }
        if (!ear) return false;
    }
    for (auto& i : updated) if (i>vertex) --i;
    std::vector<MotionMeshVertexDef> vertices(p.begin(),p.end());
    vertices.erase(vertices.begin()+vertex);
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !BuildAuthoringMeshEdit(doc,at,vertices,&updated,after)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    return CommitAmobSnapshotChange("Remove and Retriangulate Image Mesh Vertex",std::move(before),std::move(after));
}


bool MotionAuthoringController::OptimizeImageMeshTriangulation(std::uint32_t node,std::uint32_t meshIndex,
    std::uint32_t* outFlipCount) {
    if (outFlipCount) *outFlipCount=0u;
    if (liveDragActive_ || !loaded_ || IsAnim2d() || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),node,meshIndex);
    if (at>=doc.meshes.size()) return false;
    const auto& m=doc.meshes[at];
    const auto p=doc.meshVertices.subspan(m.verticesRange.offset,m.verticesRange.count);
    const auto src=doc.meshIndices.subspan(m.indicesRange.offset,m.indicesRange.count);
    if (src.empty() || src.size()%3u) return false;
    using Id=std::uint16_t;
    using Edge=std::pair<Id,Id>;
    const auto edge=[](Id a,Id b)->Edge { return a<b ? Edge{a,b} : Edge{b,a}; };
    const auto orient=[](double ax,double ay,double bx,double by,double cx,double cy) {
        return (bx-ax)*(cy-ay)-(by-ay)*(cx-ax);
    };
    const auto xy=[&](Id a,Id b,Id c){return orient(p[a].x,p[a].y,p[b].x,p[b].y,p[c].x,p[c].y);};
    const auto uv=[&](Id a,Id b,Id c){return orient(p[a].u,p[a].v,p[b].u,p[b].v,p[c].u,p[c].v);};
    const auto sq=[](double x,double y){return x*x+y*y;};
    const auto quality=[&](Id a,Id b,Id c) {
        return std::fabs(xy(a,b,c))/
            (sq(double(p[a].x)-p[b].x,double(p[a].y)-p[b].y)+
             sq(double(p[b].x)-p[c].x,double(p[b].y)-p[c].y)+
             sq(double(p[c].x)-p[a].x,double(p[c].y)-p[a].y));
    };
    const auto signedAreaOk=[](double area,double sign,double eps) {
        return std::isfinite(area) && area*sign>eps;
    };
    struct Side { std::size_t tri=0u; Id from=0u,to=0u,other=0u; };
    struct Adjacent { Side side[2]{}; unsigned count=0u; };
    std::vector<Id> tris(src.begin(),src.end());
    std::uint32_t flips=0u;
    {
        // Sweep the entire mesh, keeping every boundary/nonmanifold edge a
        // constraint. Independent flips may run in the same sweep. This is
        // quality optimization, not vertex relocation/resampling or hole filling.
        for (unsigned sweep=0u;sweep<16u;++sweep) {
            std::map<Edge,Adjacent> adjacency;
            const auto triCount=tris.size()/3u;
            for (std::size_t i=0;i<triCount;++i) {
                const Id ids[]={tris[i*3u],tris[i*3u+1u],tris[i*3u+2u]};
                if (ids[0]>=p.size() || ids[1]>=p.size() || ids[2]>=p.size() ||
                    ids[0]==ids[1] || ids[1]==ids[2] || ids[2]==ids[0]) return false;
                for (unsigned j=0;j<3u;++j) {
                    const auto a=ids[j],b=ids[(j+1u)%3u],c=ids[(j+2u)%3u];
                    auto& adj=adjacency[edge(a,b)];
                    if (adj.count<2u) adj.side[adj.count]={i,a,b,c};
                    if (adj.count<3u) ++adj.count;
                }
            }
            const auto prior=flips;
            std::vector<bool> touched(triCount,false);
            std::map<Edge,bool> inserted;
            for (const auto& item : adjacency) {
                const auto& adj=item.second;
                if (adj.count!=2u) continue;
                const auto s=adj.side[0],t=adj.side[1];
                if (s.tri==t.tri || touched[s.tri] || touched[t.tri] || s.from!=t.to || s.to!=t.from) continue;
                const Id a=s.from,b=s.to,c=s.other,d=t.other;
                const auto newEdge=edge(c,d);
                if (c==d || adjacency.count(newEdge) || inserted.count(newEdge)) continue;
                const double a0=xy(a,b,c),sign=a0>0.0?1.0:-1.0;
                if (!signedAreaOk(a0,sign,1e-8) || !signedAreaOk(xy(b,a,d),sign,1e-8) ||
                    !signedAreaOk(xy(c,d,b),sign,1e-8) || !signedAreaOk(xy(d,c,a),sign,1e-8)) continue;
                const double oldUv=uv(a,b,c),uvSign=oldUv>0.0?1.0:-1.0;
                if (!signedAreaOk(oldUv,uvSign,1e-10) || !signedAreaOk(uv(b,a,d),uvSign,1e-10) ||
                    !signedAreaOk(uv(c,d,b),uvSign,1e-10) || !signedAreaOk(uv(d,c,a),uvSign,1e-10)) continue;
                const double oldQ=(std::min)(quality(a,b,c),quality(b,a,d));
                const double newQ=(std::min)(quality(c,d,b),quality(d,c,a));
                if (!(newQ>oldQ+1e-8)) continue;
                tris[s.tri*3u]=c; tris[s.tri*3u+1u]=d; tris[s.tri*3u+2u]=b;
                tris[t.tri*3u]=d; tris[t.tri*3u+1u]=c; tris[t.tri*3u+2u]=a;
                touched[s.tri]=touched[t.tri]=true;
                inserted.emplace(newEdge,true);
                ++flips;
            }
            if (flips==prior) break;
        }
    }
    if (!flips) return true;
    std::vector<MotionMeshVertexDef> vertices(p.begin(),p.end());
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !BuildAuthoringMeshEdit(doc,at,vertices,&tris,after)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    if (!CommitAmobSnapshotChange("Optimize Image Mesh Triangulation",std::move(before),std::move(after))) return false;
    if (outFlipCount) *outFlipCount=flips;
    return true;
}


bool MotionAuthoringController::SetImageMeshPointUv(std::uint32_t node,std::uint32_t meshIndex,
    std::uint32_t vertex,float u,float v) {
    if (liveDragActive_ || !loaded_ || IsAnim2d() || !EnsureCachedDocView() ||
        !std::isfinite(u) || !std::isfinite(v) || u<0.0f || u>1.0f || v<0.0f || v>1.0f) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),node,meshIndex);
    if (at>=doc.meshes.size()) return false;
    const auto& m=doc.meshes[at];
    const auto points=doc.meshVertices.subspan(m.verticesRange.offset,m.verticesRange.count);
    const auto idx=doc.meshIndices.subspan(m.indicesRange.offset,m.indicesRange.count);
    if (vertex>=points.size() || idx.size()%3u) return false;
    if (u==points[vertex].u && v==points[vertex].v) return true;
    const auto area=[&](std::uint16_t a,std::uint16_t b,std::uint16_t c,bool edited) {
        const auto x=[&](std::uint16_t i){return double(edited && i==vertex ? u : points[i].u);};
        const auto y=[&](std::uint16_t i){return double(edited && i==vertex ? v : points[i].v);};
        return (x(b)-x(a))*(y(c)-y(a))-(y(b)-y(a))*(x(c)-x(a));
    };
    bool connected=false;
    for (std::size_t i=0;i<idx.size();i+=3u) {
        const auto a=idx[i],b=idx[i+1u],c=idx[i+2u];
        if (a>=points.size() || b>=points.size() || c>=points.size()) return false;
        if (a!=vertex && b!=vertex && c!=vertex) continue;
        connected=true;
        const double before=area(a,b,c,false),after=area(a,b,c,true);
        if (!std::isfinite(before) || !std::isfinite(after) || std::fabs(after)<1e-10 ||
            (std::fabs(before)>=1e-10 && (before>0)!=(after>0))) return false;
    }
    if (!connected) return false;
    std::vector<MotionMeshVertexDef> vertices(points.begin(),points.end());
    vertices[vertex].u=u; vertices[vertex].v=v;
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !BuildAuthoringMeshEdit(doc,at,vertices,nullptr,after)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    return CommitAmobSnapshotChange("Move Image Mesh UV",std::move(before),std::move(after));
}

bool MotionAuthoringController::UnwrapImageMeshPlanar(std::uint32_t node,std::uint32_t meshIndex) {
    return UnwrapImageMeshWithSeams(node,meshIndex,{});
}

bool MotionAuthoringController::UnwrapImageMeshWithSeams(std::uint32_t node,std::uint32_t meshIndex,
    const std::vector<std::pair<std::uint32_t,std::uint32_t>>& seams) {
    if (liveDragActive_ || !loaded_ || IsAnim2d() || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto at=FindAuthoringMesh(doc,ActiveArtboardIndex(),node,meshIndex);
    if (at>=doc.meshes.size()) return false;
    const auto& m=doc.meshes[at];
    const auto points=doc.meshVertices.subspan(m.verticesRange.offset,m.verticesRange.count);
    const auto idx=doc.meshIndices.subspan(m.indicesRange.offset,m.indicesRange.count);
    if (idx.empty() || idx.size()%3u || idx.size()/3u>2048u || points.size()>65536u) return false;
    using Id=std::uint16_t;
    const auto n=idx.size()/3u;
    std::vector<std::size_t> groups(n);
    for (std::size_t i=0;i<n;++i) groups[i]=i;
    const auto root=[&](std::size_t i) {
        while(groups[i]!=i) { groups[i]=groups[groups[i]]; i=groups[i]; }
        return i;
    };
    using Key=std::pair<Id,Id>;
    std::map<Key,bool> cut;
    if (seams.size()>idx.size()/3u) return false;
    for (const auto& e:seams) {
        if (e.first>=points.size() || e.second>=points.size() || e.first==e.second) return false;
        cut.emplace(Key{static_cast<Id>((std::min)(e.first,e.second)),
            static_cast<Id>((std::max)(e.first,e.second))},true);
    }
    struct Edge {std::size_t face; Id from; bool paired=false; std::size_t opposite=0u;};
    std::map<Key,Edge> edges;
    const auto area=[&](Id a,Id b,Id c) {
        return MeshTriangleArea(points[a].x,points[a].y,points[b].x,points[b].y,points[c].x,points[c].y);
    };
    for (std::size_t i=0;i<n;++i) {
        const Id t[]={idx[3*i],idx[3*i+1],idx[3*i+2]};
        if (t[0]>=points.size() || t[1]>=points.size() || t[2]>=points.size()) return false;
        const auto ar=area(t[0],t[1],t[2]);
        if (!std::isfinite(ar) || std::fabs(ar)<1e-8f) return false;
        for (unsigned k=0;k<3;++k) {
            const auto a=t[k],b=t[(k+1u)%3u];
            const auto key=a<b?std::make_pair(a,b):std::make_pair(b,a);
            auto [it,added]=edges.emplace(key,Edge{i,a});
            if (!added) {
                if (it->second.paired || it->second.from==a) return false;
                it->second.paired=true;
                const auto j=it->second.face;
                if ((ar>0)!=(area(idx[3*j],idx[3*j+1],idx[3*j+2])>0)) return false;
                it->second.opposite=i;
                if (!cut.count(key)) groups[root(i)]=root(j);
            }
        }
    }
    // This planar cut supports chart-separating seams only. Reject a lone slit
    // in a cyclic chart rather than claim it changed UV topology.
    for (const auto& seam:cut) {
        const auto it=edges.find(seam.first);
        if (it==edges.end() || !it->second.paired ||
            root(it->second.face)==root(it->second.opposite)) return false;
    }
    std::map<std::size_t,std::vector<std::size_t>> charts;
    for (std::size_t i=0;i<n;++i) charts[root(i)].push_back(i);
    // Reject positive-area overlaps within a chart. Separating axes of both
    // triangles accept legal shared edges and vertices without filling holes.
    for (const auto& chart:charts) {
        const auto& faces=chart.second;
        for (std::size_t i=0;i<faces.size();++i) for (std::size_t j=i+1;j<faces.size();++j) {
            const auto a=3*faces[i],b=3*faces[j];
            const auto separated=[&](std::size_t src) {
                for (unsigned k=0;k<3;++k) {
                    const auto& p=points[idx[src+k]]; const auto& q=points[idx[src+(k+1)%3]];
                    const double x=double(q.y)-p.y,y=double(p.x)-q.x;
                    const auto projection=[&](std::size_t off) {
                        const auto dot=[&](unsigned c){const auto& v=points[idx[off+c]];return x*v.x+y*v.y;};
                        return std::make_pair((std::min)({dot(0),dot(1),dot(2)}),(std::max)({dot(0),dot(1),dot(2)}));
                    };
                    const auto u=projection(a),v=projection(b);
                    if (u.second<=v.first || v.second<=u.first) return true;
                }
                return false;
            };
            if (!separated(a) && !separated(b)) return false;
        }
    }
    const auto grid=static_cast<unsigned>(std::ceil(std::sqrt(double(charts.size()))));
    if (!grid || grid>16u) return false;
    std::vector<MotionMeshVertexDef> vertices(points.begin(),points.end());
    std::vector<Id> triangles(idx.begin(),idx.end());
    std::vector<bool> assigned(points.size(),false);
    unsigned chartIndex=0;
    for (const auto& chart:charts) {
        std::map<Id,Id> remap;
        for (auto face:chart.second) for (unsigned k=0;k<3;++k)
            remap.emplace(idx[3*face+k],0u);
        const auto& first=points[remap.begin()->first];
        double loX=first.x,loY=first.y,hiX=first.x,hiY=first.y;
        for (auto& e:remap) {
            const auto& p=points[e.first];
            loX=(std::min)(loX,double(p.x)); hiX=(std::max)(hiX,double(p.x));
            loY=(std::min)(loY,double(p.y)); hiY=(std::max)(hiY,double(p.y));
        }
        const double scale=0.90/(double(grid)*(std::max)(hiX-loX,hiY-loY));
        const double ox=(double(chartIndex%grid)+0.5)/grid,oy=(double(chartIndex/grid)+0.5)/grid;
        for (auto& e:remap) {
            const auto& p=points[e.first];
            if (assigned[e.first]) {
                if (vertices.size()>=65536u) return false;
                e.second=static_cast<Id>(vertices.size());
                vertices.push_back(p);
            } else { e.second=e.first; assigned[e.first]=true; }
            vertices[e.second].u=static_cast<float>(ox+(p.x-(hiX+loX)*0.5)*scale);
            vertices[e.second].v=static_cast<float>(oy+(p.y-(hiY+loY)*0.5)*scale);
        }
        for (auto face:chart.second) for (unsigned k=0;k<3;++k) triangles[3*face+k]=remap.at(idx[3*face+k]);
        ++chartIndex;
    }
    for (std::size_t i=0;i<triangles.size();i+=3u) {
        const auto& a=vertices[triangles[i]]; const auto& b=vertices[triangles[i+1]]; const auto& c=vertices[triangles[i+2]];
        const float ar=MeshTriangleArea(a.u,a.v,b.u,b.v,c.u,c.v);
        if (!std::isfinite(ar) || std::fabs(ar)<1e-10f) return false;
    }
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !BuildAuthoringMeshEdit(doc,at,vertices,&triangles,after)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    return CommitAmobSnapshotChange(seams.empty()?"Planar Unwrap Image Mesh":"Cut and Pack Image Mesh UV Seams",std::move(before),std::move(after));
}

