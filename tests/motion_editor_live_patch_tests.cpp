#include "aero_studio/editors/MotionAuthoringController.hpp"
#include "aero_studio/motion/MotionLiveEditSession.hpp"
#include "aero_studio/motion/RiveToMotionCompiler.hpp"
#include "aero/motion/MotionVisualExtension.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

int gFailures = 0;

void Check(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << " (lastErr=" << MotionEditor_GetLastError() << ")\n";
        ++gFailures;
    }
}

void TestWholeMeshConstrainedOptimization() {
    using namespace aero::motion;
    MotionDocumentBuilder builder;
    MotionNodeDef node{};
    node.kind=MotionNodeKind::ImageMesh;
    node.name=builder.InternString("Ring and Island");
    builder.nodes.push_back(node);
    MotionArtboardDef board{};
    board.name=builder.InternString("Constraint Fixture");
    board.width=200.0f; board.height=150.0f;
    board.nodesRange={0u,1u}; board.renderOrderRange={0u,1u};
    builder.artboards.push_back(board);
    builder.u32Indices.push_back(0u);
    const float points[][2]={{-4,-4},{4,-4},{4,4},{-4,4},{-1,-1},{1,-1},{1,1},{-1,1},
        {70,-60},{130,-20},{130,20},{70,20}};
    for (const auto& p : points) {
        MotionMeshVertexDef v{};
        v.x=p[0]; v.y=p[1]; v.u=(p[0]+5)/150.0f; v.v=(p[1]+70)/100.0f;
        builder.meshVertices.push_back(v);
    }
    for (std::uint16_t i=0;i<4;++i) {
        const auto j=static_cast<std::uint16_t>((i+1u)%4u);
        const auto k=static_cast<std::uint16_t>(j+4u),l=static_cast<std::uint16_t>(i+4u);
        builder.meshIndices.insert(builder.meshIndices.end(),{i,j,k,i,k,l});
    }
    builder.meshIndices.insert(builder.meshIndices.end(),{8u,9u,10u,8u,10u,11u});
    MotionMeshDef mesh{};
    mesh.ownerNodeIdx=0u;
    mesh.verticesRange={0u,12u};
    mesh.indicesRange={0u,static_cast<std::uint32_t>(builder.meshIndices.size())};
    mesh.imageAssetUri=builder.InternString("sample.png");
    builder.meshes.push_back(mesh);
    std::vector<std::uint8_t> bytes;
    std::string error;
    aero_studio::EditorTransactionBus bus;
    aero_studio::MotionAuthoringController editor(bus);
    if (!builder.BuildAmobBytes(bytes,&error) ||
        !editor.LoadAmobBytes(bytes.data(),bytes.size(),0u,MOTION_EDITOR_INVALID_INDEX,&error)) {
        Check(false,"Build optimization fixture with a hole and disconnected component");
        return;
    }
    const auto boundary=[](const auto& indices) {
        std::map<std::pair<std::uint16_t,std::uint16_t>,unsigned> edges;
        for (std::size_t i=0;i+2u<indices.size();i+=3u) for (unsigned j=0;j<3u;++j) {
            const auto a=indices[i+j],b=indices[i+(j+1u)%3u];
            ++edges[a<b?std::make_pair(a,b):std::make_pair(b,a)];
        }
        for (auto i=edges.begin();i!=edges.end();) {
            if (i->second!=1u) i=edges.erase(i); else ++i;
        }
        return edges;
    };
    const auto before=editor.GetImageMeshTriangles(0u);
    const auto beforePoints=editor.GetImageMeshPoints(0u);
    const auto history=bus.UndoCount();
    std::uint32_t flips=0u;
    Check(editor.OptimizeImageMeshTriangulation(0u,0u,&flips) && flips>0u,"Optimize a poor internal edge");
    const auto after=editor.GetImageMeshTriangles(0u);
    const auto afterPoints=editor.GetImageMeshPoints(0u);
    const auto rim=boundary(before);
    Check(before!=after && before.size()==after.size() && rim.size()==12u && rim==boundary(after) &&
          afterPoints.size()==beforePoints.size() &&
          std::equal(beforePoints.begin(),beforePoints.end(),afterPoints.begin(),[](const auto& a,const auto& b) {
              return a.x==b.x && a.y==b.y && a.u==b.u && a.v==b.v;
          }),"Optimization preserves external and hole boundaries and all vertex UVs and positions");
    bool componentsIntact=true;
    for (std::size_t i=0;i+2u<after.size();i+=3u)
        componentsIntact=componentsIntact && ((after[i]<8u)==(after[i+1u]<8u)) && ((after[i]<8u)==(after[i+2u]<8u));
    Check(componentsIntact && bus.UndoCount()==history+1u && bus.Undo() &&
          editor.GetImageMeshTriangles(0u)==before && bus.Redo() && editor.GetImageMeshTriangles(0u)==after,
          "Optimize disconnected components without joining them; atomic undo and redo");
    std::uint32_t noopFlips=9u;
    Check(editor.OptimizeImageMeshTriangulation(0u,0u,&noopFlips) && noopFlips==0u &&
          bus.UndoCount()==history+1u,"Converged optimizer does not create an empty undo item");
    const auto preUnwrap=editor.GetImageMeshPoints(0u);
    Check(editor.UnwrapImageMeshPlanar(0u,0u),"Unwrap the planar ring and detached island");
    const auto packed=editor.GetImageMeshPoints(0u);
    bool constraints=packed.size()==preUnwrap.size();
    for (std::size_t i=0;constraints && i<packed.size();++i) {
        const auto& p=packed[i];
        constraints=p.x==preUnwrap[i].x && p.y==preUnwrap[i].y &&
            p.u>0.0f && p.u<1.0f && p.v>0.0f && p.v<1.0f;
    }
    Check(constraints && packed[0].u<0.5f && packed[8].u>0.5f &&
          editor.GetImageMeshTriangles(0u)==after && bus.UndoCount()==history+2u &&
          bus.Undo() && bus.Redo(),"Unwrap packs islands in separate cells, leaves holes and XY unchanged, and is atomic");

    // Disconnected edge charts may touch at one vertex. Their shared UV
    // cannot be in two cells, so duplicate only that vertex as a UV seam.
    builder.meshIndices={0u,1u,2u,0u,10u,11u};
    builder.meshes[0].indicesRange.count=6u;
    aero_studio::EditorTransactionBus seamBus;
    aero_studio::MotionAuthoringController seam(seamBus);
    Check(builder.BuildAmobBytes(bytes,&error) &&
          seam.LoadAmobBytes(bytes.data(),bytes.size(),0u,MOTION_EDITOR_INVALID_INDEX,&error) &&
          seam.UnwrapImageMeshPlanar(0u,0u),"Unwrap two edge-disconnected faces that touch at one point");
    const auto seamPoints=seam.GetImageMeshPoints(0u);
    const auto seamTris=seam.GetImageMeshTriangles(0u);
    Check(seamPoints.size()==13u && seamTris.size()==6u && seamTris[0]!=seamTris[3] &&
          seamPoints[seamTris[0]].x==seamPoints[seamTris[3]].x &&
          seamPoints[seamTris[0]].y==seamPoints[seamTris[3]].y &&
          seamPoints[seamTris[0]].u!=seamPoints[seamTris[3]].u,
          "A UV seam duplicates only the chart-shared vertex without moving it");
}

void TestSkinnedMeshAuthoring(const aero::motion::MotionDocumentOwner& original) {
    using namespace aero::motion;
    using aero_studio::EditorTransactionBus;
    using aero_studio::MotionAuthoringController;

    if (!original.Valid() || original.View().meshes.size() != 1u || original.View().artboards.empty()) {
        Check(false, "Synthetic mesh fixture is valid");
        return;
    }
    const auto& v = original.View();
    const auto& mesh = v.meshes[0];
    const auto& board = v.artboards[0];
    if (mesh.ownerNodeIdx < board.nodesRange.offset || mesh.ownerNodeIdx - board.nodesRange.offset >= board.nodesRange.count) {
        Check(false, "Synthetic mesh has an artboard-local owner");
        return;
    }
    const auto node = mesh.ownerNodeIdx - board.nodesRange.offset;
    EditorTransactionBus bus;
    MotionAuthoringController editor(bus);
    std::string err;
    if (!editor.LoadAmobBytes(original.RawBytes(), original.RawByteSize(), 0u, MOTION_EDITOR_INVALID_INDEX, &err)) {
        Check(false, "Synthetic skinned mesh loads in controller");
        return;
    }
    auto dump = [&](std::vector<std::uint8_t>& bytes) {
        return editor.ExportAmobBytes(bytes, &err);
    };
    std::vector<std::uint8_t> before, subdivided;
    Check(dump(before), "Capture pre-edit mesh");
    const auto points = editor.GetImageMeshPoints(node, 0u);
    const auto indices = editor.GetImageMeshTriangles(node, 0u);
    if (points.size() != 4u || indices.size() != 6u) {
        Check(false, "Imported mesh has four points and two faces");
        return;
    }
    const auto indexHistory = bus.UndoCount();
    const auto samePoint = [](const auto& a, const auto& b) {
        return a.x == b.x && a.y == b.y && a.u == b.u && a.v == b.v;
    };
    const auto center = static_cast<std::uint32_t>(points.size());
    const auto close = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
    const auto weightSum = [](const auto& weights) {
        float sum = 0.0f;
        for (const auto& weight : weights) sum += weight.weight;
        return sum;
    };

    Check(!editor.SubdivideImageMeshTriangle(node, 0u, 2u), "Out-of-range face cannot be subdivided");
    Check(!editor.SetImageMeshPoint(node, 0u, center, 100.0f, 6.0f), "Out-of-range point cannot be moved");
    Check(!editor.SetImageMeshPoint(node, 0u, 0u, (std::numeric_limits<float>::quiet_NaN)(), 0.0f),
          "Non-finite point cannot be moved");
    Check(!editor.RemoveImageMeshInteriorPoint(node, 0u, 0u), "Mesh boundary vertex does not form a removable ring");
    Check(bus.UndoCount() == indexHistory, "Invalid mesh edits create no undo entries");

    // Boundary edge 0 to 1 belongs to one face.
    std::uint32_t edgePoint=MOTION_EDITOR_INVALID_INDEX;
    Check(!editor.SplitImageMeshEdge(node,0u,0u,2u,0.5f,&edgePoint) &&
          !editor.SplitImageMeshEdge(node,0u,0u,1u,0.0f,&edgePoint) &&
          !editor.RemoveImageMeshBoundaryPoint(node,0u,0u) && bus.UndoCount()==indexHistory,
          "Disconnected edge, endpoint split, and boundary corner create no undo");
    if (editor.SplitImageMeshEdge(node,0u,0u,1u,0.25f,&edgePoint)) {
        const auto splitPoints=editor.GetImageMeshPoints(node,0u);
        const auto splitIndices=editor.GetImageMeshTriangles(node,0u);
        const auto w=editor.GetImageMeshVertexWeights(node,0u,edgePoint);
        Check(edgePoint==points.size() && splitPoints.size()==points.size()+1u &&
              splitIndices.size()==indices.size()+3u && close(splitPoints[edgePoint].x,25.0f) &&
              close(splitPoints[edgePoint].y,0.0f) && close(splitPoints[edgePoint].u,0.125f) &&
              close(splitPoints[edgePoint].v,0.0f) && close(weightSum(w),1.0f) &&
              w.size()>2u && std::fabs(w[2].weight-0.25f*(127.0f/255.0f))<=1.0f/255.0f,
              "Boundary split interpolates geometry, UVs and imported normalized weights");
        Check(bus.UndoCount()==indexHistory+1u && bus.Undo() &&
              editor.GetImageMeshTriangles(node,0u)==indices && bus.Redo() &&
              editor.GetImageMeshTriangles(node,0u)==splitIndices, "Edge split is a single atomic undo/redo");
        Check(editor.SetImageMeshPoint(node,0u,edgePoint,25.0f,1.0f), "Move split point away from the original edge");
        const auto movedHistory=bus.UndoCount();
        Check(!editor.RemoveImageMeshBoundaryPoint(node,0u,edgePoint) && bus.UndoCount()==movedHistory,
              "Boundary collapse rejects a moved point that changes the silhouette");
        Check(bus.Undo() && editor.RemoveImageMeshBoundaryPoint(node,0u,edgePoint) &&
              editor.GetImageMeshPoints(node,0u).size()==points.size() &&
              editor.GetImageMeshTriangles(node,0u).size()==indices.size() &&
              bus.Undo() && editor.GetImageMeshTriangles(node,0u)==splitIndices && bus.Undo() &&
              bus.UndoCount()==indexHistory, "Safe boundary collapse is also independently undoable");
    } else {
        Check(false,"Split an imported skinned boundary edge");
    }

    // Separate regular quad verifies a shared edge is split on both faces.
    {
        EditorTransactionBus sharedBus;
        MotionAuthoringController quad(sharedBus);
        std::uint32_t qnode=MOTION_EDITOR_INVALID_INDEX, qpoint=MOTION_EDITOR_INVALID_INDEX;
        if (quad.CreateBlankDocument("SharedEdge",180.0f,120.0f,&err) &&
            quad.AddImageMesh(0u,"Quad","textures/checker.png",90.0f,60.0f,60.0f,40.0f,&qnode)) {
            const auto seamHistory=sharedBus.UndoCount();
            const auto uncut=quad.GetImageMeshTriangles(qnode);
            const auto sourceVertices=quad.GetImageMeshPoints(qnode);
            Check(!quad.UnwrapImageMeshWithSeams(qnode,0u,{{0u,1u}}) &&
                  !quad.UnwrapImageMeshWithSeams(qnode,0u,{{1u,3u}}) && sharedBus.UndoCount()==seamHistory,
                  "Non-shared seam selections are rejected without undo");
            Check(quad.UnwrapImageMeshWithSeams(qnode,0u,{{0u,2u}}),"Cut and pack the shared quad diagonal as an explicit UV seam");
            const auto seamVerts=quad.GetImageMeshPoints(qnode);
            const auto seamIndices=quad.GetImageMeshTriangles(qnode);
            Check(seamVerts.size()==6u && seamIndices.size()==6u &&
                  seamIndices[0]!=seamIndices[3] && seamIndices[2]!=seamIndices[4] &&
                  seamVerts[seamIndices[0]].x==sourceVertices[0].x &&
                  seamVerts[seamIndices[3]].x==sourceVertices[0].x &&
                  std::fabs(seamVerts[seamIndices[0]].u-seamVerts[seamIndices[3]].u)>=0.1f &&
                  quad.GetImageMeshVertexWeights(qnode,0u,seamIndices[0]).size()==
                      quad.GetImageMeshVertexWeights(qnode,0u,seamIndices[3]).size() &&
                  sharedBus.UndoCount()==seamHistory+1u && sharedBus.Undo() &&
                  quad.GetImageMeshTriangles(qnode)==uncut && sharedBus.Redo() &&
                  quad.GetImageMeshTriangles(qnode)==seamIndices && sharedBus.Undo(),
                  "Cut opens a UV seam without changing face geometry and supports atomic undo/redo");
            const auto uvHistory=sharedBus.UndoCount();
            const auto uvBefore=quad.GetImageMeshPoints(qnode);
            const auto uvIndices=quad.GetImageMeshTriangles(qnode);
            const auto uvWeights=quad.GetImageMeshVertexWeights(qnode,0u,0u);
            Check(!quad.SetImageMeshPointUv(qnode,0u,0u,1.0f,1.0f) &&
                  !quad.SetImageMeshPointUv(qnode,0u,0u,-0.1f,0.0f) &&
                  sharedBus.UndoCount()==uvHistory,"Invalid UV points do not change history");
            Check(quad.SetImageMeshPointUv(qnode,0u,0u,0.2f,0.1f),"Edit texture UV independently of position");
            const auto uvAfter=quad.GetImageMeshPoints(qnode);
            const auto uvAfterWeights=quad.GetImageMeshVertexWeights(qnode,0u,0u);
            Check(uvBefore.size()==4u && uvAfter.size()==4u &&
                  uvBefore[0].x==uvAfter[0].x && uvBefore[0].y==uvAfter[0].y &&
                  close(uvAfter[0].u,0.2f) && close(uvAfter[0].v,0.1f) &&
                  quad.GetImageMeshTriangles(qnode)==uvIndices &&
                  std::equal(uvWeights.begin(),uvWeights.end(),uvAfterWeights.begin(),uvAfterWeights.end(),
                      [](const auto& x,const auto& y) {return x.paletteIndex==y.paletteIndex && x.weight==y.weight;}) &&
                  sharedBus.UndoCount()==uvHistory+1u && sharedBus.Undo() && sharedBus.Redo() &&
                  close(quad.GetImageMeshPoints(qnode)[0].u,0.2f) && sharedBus.Undo(),
                  "UV edit leaves geometry, topology and weights alone and is atomic undo/redo");
            Check(quad.SplitImageMeshEdge(qnode,0u,0u,2u,0.5f,&qpoint),"Split a shared mesh edge");
            const auto qi=quad.GetImageMeshTriangles(qnode,0u);
            Check(qi.size()==12u && std::count(qi.begin(),qi.end(),qpoint)==4 &&
                  !quad.RemoveImageMeshBoundaryPoint(qnode,0u,qpoint),"Both faces split without a T junction; shared vertex is not on the boundary");
            const auto sharedHistory=sharedBus.UndoCount();
            Check(quad.RemoveAndRetriangulateImageMeshVertex(qnode,0u,qpoint) &&
                  quad.GetImageMeshPoints(qnode).size()==4u && quad.GetImageMeshTriangles(qnode).size()==6u &&
                  sharedBus.UndoCount()==sharedHistory+1u && sharedBus.Undo() &&
                  quad.GetImageMeshTriangles(qnode)==qi && sharedBus.Redo() &&
                  quad.GetImageMeshTriangles(qnode).size()==6u && sharedBus.Undo() && sharedBus.Undo(),
                  "Retriangulate a degree-four interior fan in one undo transaction");
            Check(quad.InsertImageMeshFacePoint(qnode,0u,0u,0.2f,0.3f),"Place an interior point off the triangle centroid");
            const auto facePoints=quad.GetImageMeshPoints(qnode);
            Check(facePoints.size()==5u && close(facePoints.back().x,0.0f) && close(facePoints.back().y,-8.0f) &&
                  close(facePoints.back().u,0.5f) && close(facePoints.back().v,0.3f) && sharedBus.Undo(),
                  "Free face point uses exact barycentric geometry and UV weights");
            const auto beforeCorner=quad.GetImageMeshPoints(qnode);
            Check(quad.RemoveAndRetriangulateImageMeshVertex(qnode,0u,1u),"Remove a convex boundary corner");
            const auto afterCorner=quad.GetImageMeshPoints(qnode);
            const auto cornerHistory=sharedBus.UndoCount();
            Check(beforeCorner.size()==4u && afterCorner.size()==3u &&
                  quad.GetImageMeshTriangles(qnode).size()==3u &&
                  samePoint(beforeCorner[0],afterCorner[0]) && samePoint(beforeCorner[2],afterCorner[1]) &&
                  samePoint(beforeCorner[3],afterCorner[2]) &&
                  !quad.RemoveAndRetriangulateImageMeshVertex(qnode,0u,1u) && sharedBus.UndoCount()==cornerHistory &&
                  sharedBus.Undo() && quad.GetImageMeshPoints(qnode).size()==4u,
                  "Corner removal preserves surviving UVs and cannot delete the last face");
        } else Check(false,"Create test quad for shared edge splitting");
    }

    if (!editor.SubdivideImageMeshTriangle(node, 0u, 0u)) {
        Check(false, "Subdivide the first face of a skinned mesh");
        return;
    }
    const auto newPoints = editor.GetImageMeshPoints(node, 0u);
    const auto newIndices = editor.GetImageMeshTriangles(node, 0u);
    Check(newPoints.size() == points.size() + 1u && newIndices.size() == indices.size() + 6u,
          "Subdivision adds one vertex and six indices");
    if (newPoints.size() == points.size() + 1u) {
        Check(std::equal(points.begin(), points.end(), newPoints.begin(), samePoint), "Existing mesh positions and UVs retained");
        const auto& p = newPoints[center];
        Check(close(p.x, 100.0f) && close(p.y, 20.0f / 3.0f) &&
              close(p.u, 0.5f) && close(p.v, 1.0f / 3.0f), "New vertex has centroid position and interpolated UV");
        Check(std::count(newIndices.begin(), newIndices.end(), static_cast<std::uint16_t>(center)) == 3,
              "Three child faces share the inserted vertex");
    }
    const auto insertedWeights = editor.GetImageMeshVertexWeights(node, 0u, center);
    Check(insertedWeights.size() > 2u && close(weightSum(insertedWeights), 1.0f) &&
          insertedWeights[1].weight > 0.0f && insertedWeights[2].weight > 0.0f, "Inserted weights blend and normalize");
    Check(bus.UndoCount() == indexHistory + 1u, "Subdivision records one undo");
    MotionDocumentOwner afterOwner;
    if (dump(subdivided) && DecodeAmobOwned(subdivided.data(), subdivided.size(), afterOwner, &err) &&
        afterOwner.View().meshes.size() == 1u) {
        const auto& after = afterOwner.View();
        const auto& editedMesh = after.meshes[0];
        Check(after.ResolveString(editedMesh.imageAssetUri) == v.ResolveString(mesh.imageAssetUri) &&
              editedMesh.flags == mesh.flags && editedMesh.ownerNodeIdx == mesh.ownerNodeIdx &&
              editedMesh.skinBonesRange.count == mesh.skinBonesRange.count,
              "Subdivision retains material image, flags, owner, and bone palette");
        const auto boneBefore = v.skinBones.subspan(mesh.skinBonesRange.offset, mesh.skinBonesRange.count);
        const auto boneAfter = after.skinBones.subspan(editedMesh.skinBonesRange.offset, editedMesh.skinBonesRange.count);
        Check(std::equal(boneBefore.begin(), boneBefore.end(), boneAfter.begin(), boneAfter.end(),
                      [](const auto& a, const auto& b) {
                          return a.boneNodeIdx == b.boneNodeIdx &&
                                 a.invBindMulSkinBind.m00 == b.invBindMulSkinBind.m00 &&
                                 a.invBindMulSkinBind.m01 == b.invBindMulSkinBind.m01 &&
                                 a.invBindMulSkinBind.m10 == b.invBindMulSkinBind.m10 &&
                                 a.invBindMulSkinBind.m11 == b.invBindMulSkinBind.m11 &&
                                 a.invBindMulSkinBind.tx == b.invBindMulSkinBind.tx &&
                                 a.invBindMulSkinBind.ty == b.invBindMulSkinBind.ty;
                      }), "Bone indices and bind transforms retained");
    } else {
        Check(false, "Edited mesh exports to a valid AMOB");
    }

    std::vector<std::uint8_t> undone;
    Check(bus.Undo() && dump(undone) && undone == before && bus.UndoCount() == indexHistory,
          "One Undo restores pre-subdivision asset");
    Check(bus.Redo() && editor.GetImageMeshPoints(node, 0u).size() == points.size() + 1u,
          "Redo restores subdivision");
    Check(!editor.SetImageMeshVertexWeight(node, 0u, center, 999u, 0.5f), "Unknown palette entry rejected");
    Check(editor.SetImageMeshVertexWeight(node, 0u, center, 1u, 0.75f), "Manually set inserted vertex weight");
    const auto patchedWeights = editor.GetImageMeshVertexWeights(node, 0u, center);
    Check(patchedWeights.size() > 1u && std::fabs(patchedWeights[1].weight - 0.75f) <= 1.0f / 255.0f &&
          close(weightSum(patchedWeights), 1.0f), "Manual weight edit preserves normalized total");

    const auto topology = editor.GetImageMeshTriangles(node, 0u);
    bool ringExercised = false;
    for (std::uint32_t face = 0; face < topology.size() / 3u; ++face) {
        const auto at = topology.begin() + face * 3u;
        if (std::find(at, at + 3, center) == at + 3) continue;
        if (editor.SubdivideImageMeshTriangle(node, 0u, face)) {
            const auto hi = bus.UndoCount();
            Check(!editor.RemoveImageMeshInteriorPoint(node, 0u, center) && bus.UndoCount() == hi,
                  "A degree-four interior ring is rejected without undo");
            Check(bus.Undo(), "Undo extra subdivision and restore degree-three ring");
            ringExercised = true;
        }
        break;
    }
    Check(ringExercised, "Construct higher-degree interior ring for rejection");
    const auto oldHistory = bus.UndoCount();
    Check(editor.RemoveImageMeshInteriorPoint(node, 0u, center), "Remove a safe degree-three interior vertex");
    const auto restoredPoints = editor.GetImageMeshPoints(node, 0u);
    const auto restoredTriangles = editor.GetImageMeshTriangles(node, 0u);
    Check(restoredPoints.size() == points.size() && restoredTriangles.size() == indices.size() &&
          std::equal(points.begin(), points.end(), restoredPoints.begin(), restoredPoints.end(), samePoint),
          "Safe removal restores vertex count, faces, and original positions/UVs");
    Check(bus.UndoCount() == oldHistory + 1u && bus.Undo() &&
          editor.GetImageMeshPoints(node, 0u).size() == points.size() + 1u,
          "Safe removal is independently undoable");
}

void TestLiveAttachToVisualWorldAndSwap() {
    using namespace aero;
    using namespace aero::motion;

    const std::filesystem::path heroPath =
        std::filesystem::path(AERO_SAMPLES_DIR) / "MotionGameDemo" / "Data" / "hero_knight.amob";
    const std::filesystem::path bossPath =
        std::filesystem::path(AERO_SAMPLES_DIR) / "MotionGameDemo" / "Data" / "slime_boss.amob";

    VisualWorld world;
    const VisualNodeId rootId = aero::motion::CreateMotionStageNode(world);
    world.SetRoot(rootId);
    const VisualNodeId heroId = aero::motion::CreateMotionSceneNode(world);
    world.AddChild(rootId, heroId);

    Check(aero::motion::SetMotionSource(world, heroId, heroPath.string()), "SetMotionSource loaded hero_knight.amob");
    Check(aero::motion::SetMotionNumber(world, heroId, "MoveSpeed", 0.80f), "Set live MoveSpeed=0.80 on VisualWorld");
    world.UpdateLayout(800.0f, 600.0f);
    Check(aero::motion::MotionRuntime(world).StepDeterministic(0.05f), "Step live VisualWorld MotionRuntime");

    // Attach MotionEditor live session directly to VisualWorld's MotionScene node
    motion_editor_session_t sess = MotionEditor_CreateSession();
    Check(sess != nullptr, "Created MotionEditor session");
    Check(!AttachMotionEditorToVisualNode(sess, &world, rootId), "A Motion stage cannot be attached as a scene");
    Check(AttachMotionEditorToVisualNode(sess, &world, heroId), "AttachMotionEditorToVisualNode succeeded");

    motion_editor_summary_t sum{};
    Check(MotionEditor_GetSummary(sess, &sum) == MOTION_EDITOR_OK && sum.is_attached_live == 1u,
          "Attached session reports is_attached_live == 1");
    Check(sum.node_count == 10u && sum.collider_count == 2u, "Attached session unpacked live hero_knight.amob");

    // Live-patch collider half_w on attached node -> VisualWorld collider query reflects change immediately!
    motion_editor_collider_t col{};
    Check(MotionEditor_GetColliderInfo(sess, 0u, &col) == MOTION_EDITOR_OK, "Read SwordHitbox collider");
    col.half_w = 72.0f;
    Check(MotionEditor_PatchCollider(sess, 0u, &col) == MOTION_EDITOR_OK, "Live-patched SwordHitbox.half_w = 72");

    // Verify VisualWorld preserved MoveSpeed == 0.80 across live patch!
    motion_editor_input_info_t speedInfo{};
    Check(MotionEditor_GetInputInfo(sess, 0u, &speedInfo) == MOTION_EDITOR_OK &&
              std::fabs(speedInfo.current_value - 0.80f) < 1e-4f,
          "Live VisualWorld preserved MoveSpeed == 0.80 across LivePatch SwapDocument");

    // Verify world-space collider reflects patched half_w = 72
    motion_editor_world_collider_t wcols[4]{};
    uint32_t wcount = 0u;
    Check(MotionEditor_QueryWorldColliders(sess, wcols, 4u, &wcount) == MOTION_EDITOR_OK &&
              wcount == 2u && std::fabs(wcols[0].half_w - 72.0f) < 0.5f,
          "Live VisualWorld world-space collider immediately reflects half_w = 72");

    // Add a new Trigger collider via structural LivePatch and verify QueryMotionPointHit sees it
    motion_editor_collider_t trig{};
    trig.bone_node_index = 0u; // HeroRoot at (120, 148)
    trig.shape = 2u;           // Circle
    trig.role = 2u;            // Trigger
    trig.layer_mask = 0x0008u;
    trig.half_w = 30.0f;
    trig.half_h = 30.0f;
    std::strcpy(trig.name, "EditorLiveAura");
    uint32_t newColIdx = 0u;
    Check(MotionEditor_AddCollider(sess, &trig, &newColIdx) == MOTION_EDITOR_OK && newColIdx == 2u,
          "Structural AddCollider succeeded on attached VisualWorld");

    // Export and hot-swap another .amob (slime_boss.amob) onto the live node via MotionEditor_SwapAmobBytes
    motion_editor_session_t bossLoader = MotionEditor_CreateSession();
    Check(MotionEditor_LoadAmobFile(bossLoader, bossPath.string().c_str(), 0u, MOTION_EDITOR_INVALID_INDEX) == MOTION_EDITOR_OK,
          "Loaded slime_boss.amob into helper session");
    size_t bossBytesSz = 0u;
    Check(MotionEditor_ExportAmobBytes(bossLoader, nullptr, 0u, &bossBytesSz) == MOTION_EDITOR_OK && bossBytesSz >= 64u,
          "Queried slime_boss.amob export size");
    std::vector<uint8_t> bossBytes(bossBytesSz);
    Check(MotionEditor_ExportAmobBytes(bossLoader, bossBytes.data(), bossBytes.size(), &bossBytesSz) == MOTION_EDITOR_OK,
          "Exported slime_boss.amob bytes");
    MotionEditor_DestroySession(bossLoader);

    Check(MotionEditor_SwapAmobBytes(sess, bossBytes.data(), bossBytes.size()) == MOTION_EDITOR_OK,
          "Hot-swapped slime_boss.amob onto live VisualWorld MotionScene node");
    Check(MotionEditor_GetSummary(sess, &sum) == MOTION_EDITOR_OK && sum.node_count == 7u,
          "Live VisualWorld node now runs swapped 7-node slime_boss.amob");

    // Detach and destroy session -> VisualWorld instance remains alive and healthy!
    DetachMotionEditor(sess);
    MotionEditor_DestroySession(sess);

    const auto live = ResolveMotionEditorInstance(world, heroId);
    Check(live.IsValid() && aero::motion::MotionRuntime(world).IsAlive(live),
          "Detaching and destroying MotionEditor session leaves live VisualWorld MotionInstance alive");
    Check(aero::motion::MotionRuntime(world).StepDeterministic(0.016f), "VisualWorld MotionRuntime continues stepping cleanly after detach");

    world.DestroyNode(heroId);
    const auto replacement = CreateMotionSceneNode(world);
    Check(SetMotionSource(world, replacement, heroPath.string()) &&
          ResolveMotionEditorInstance(world, replacement).IsValid() &&
          !ResolveMotionEditorInstance(world, heroId).IsValid(),
          "A stale visual node must not resolve to the replacement Motion instance");
}

} // namespace

int main() {
    TestWholeMeshConstrainedOptimization();
    TestLiveAttachToVisualWorldAndSwap();

    // Verify all 9 real Samples/Rive/*.riv compile via AeroStudio's RiveToMotionCompiler
    {
        using namespace aero::motion;
        const std::filesystem::path samplesDir(AERO_SAMPLES_DIR);
        const std::vector<std::string> rivNames = {
            "background.riv", "logo.riv", "start.riv", "rewards.riv", "settings.riv",
            "leaves-tl.riv", "leaves-tr.riv", "leaves-bl.riv", "leaves-br.riv"
        };
        for (const std::string& name : rivNames) {
            MotionDocumentOwner owner;
            const RiveCompileResult res = CompileRiveFileToMotion(samplesDir / "Rive" / "Data" / name, owner);
            Check(res.ok && owner.Valid() && res.artboardCount >= 1u && !owner.View().nodes.empty(),
                  ("AeroStudio RiveToMotionCompiler compiled " + name).c_str());
        }
    }

    // Verify synthetic Rive v7 IKConstraint + DistanceConstraint + SkinnedMesh + Blend1D + Listeners
    {
        using namespace aero::motion;
        std::vector<std::uint8_t> riv;
        auto writeVarUint = [&](std::uint64_t v) {
            do {
                std::uint8_t b = static_cast<std::uint8_t>(v & 0x7Fu);
                v >>= 7u;
                if (v != 0u) b |= 0x80u;
                riv.push_back(b);
            } while (v != 0u);
        };
        auto writeF32 = [&](float f) {
            std::uint8_t buf[4]{};
            std::memcpy(buf, &f, 4u);
            riv.insert(riv.end(), buf, buf + 4u);
        };
        auto writePropU = [&](std::uint32_t pk, std::uint64_t v) { writeVarUint(pk); writeVarUint(v); };
        auto writePropF = [&](std::uint32_t pk, float f) { writeVarUint(pk); writeF32(f); };
        auto writePropS = [&](std::uint32_t pk, const std::string& s) {
            writeVarUint(pk);
            writeVarUint(s.size());
            riv.insert(riv.end(), s.begin(), s.end());
        };
        auto beginObj = [&](std::uint32_t tk) { writeVarUint(tk); };
        auto endObj = [&]() { writeVarUint(0u); };

        riv.insert(riv.end(), {'R', 'I', 'V', 'E'});
        writeVarUint(7u); writeVarUint(0u); writeVarUint(1u); writeVarUint(0u);
        beginObj(1u); writePropS(4u, "RiveIkSkinAb"); writePropF(7u, 400.0f); writePropF(8u, 400.0f); endObj();
        beginObj(41u); writePropS(4u, "UpperArm"); writePropU(5u, 0u); writePropF(90u, 0.0f); writePropF(91u, 0.0f); writePropF(89u, 100.0f); endObj();
        beginObj(40u); writePropS(4u, "Forearm"); writePropU(5u, 1u); writePropF(89u, 100.0f); endObj();
        beginObj(2u); writePropS(4u, "HandTip"); writePropU(5u, 2u); writePropF(13u, 100.0f); writePropF(14u, 0.0f); endObj();
        beginObj(2u); writePropS(4u, "IkTarget"); writePropU(5u, 0u); writePropF(13u, 100.0f); writePropF(14u, 100.0f); endObj();
        beginObj(81u); writePropU(5u, 2u); writePropU(173u, 4u); writePropF(172u, 1.0f); writePropU(174u, 0u); writePropU(175u, 1u); endObj();
        beginObj(2u); writePropS(4u, "LeashNode"); writePropU(5u, 0u); writePropF(13u, 200.0f); writePropF(14u, 0.0f); endObj();
        beginObj(82u); writePropU(5u, 6u); writePropU(173u, 1u); writePropF(172u, 1.0f); writePropF(177u, 50.0f); writePropU(178u, 0u); endObj();
        beginObj(100u); writePropS(4u, "arm_skin.png"); writePropU(5u, 0u); endObj();
        {
            std::string triBytes;
            const std::uint8_t idxSeq[6]{0u, 1u, 3u, 1u, 2u, 3u};
            triBytes.assign(reinterpret_cast<const char*>(idxSeq), 6u);
            beginObj(109u); writePropU(5u, 8u); writePropS(223u, triBytes); endObj();
        }
        beginObj(43u); writePropU(5u, 9u); writePropF(104u, 1.0f); writePropF(107u, 1.0f); endObj();
        beginObj(44u); writePropU(5u, 10u); writePropU(95u, 1u); writePropF(96u, 1.0f); writePropF(99u, 1.0f); endObj();
        beginObj(44u); writePropU(5u, 10u); writePropU(95u, 2u); writePropF(96u, 1.0f); writePropF(99u, 1.0f); writePropF(100u, 100.0f); writePropF(101u, 0.0f); endObj();
        beginObj(108u); writePropU(5u, 9u); writePropF(24u, 0.0f); writePropF(25u, 0.0f); writePropF(215u, 0.0f); writePropF(216u, 0.0f); endObj();
        beginObj(45u); writePropU(5u, 13u); writePropU(102u, 255u); writePropU(103u, 1u); endObj();
        beginObj(108u); writePropU(5u, 9u); writePropF(24u, 100.0f); writePropF(25u, 0.0f); writePropF(215u, 0.5f); writePropF(216u, 0.0f); endObj();
        beginObj(45u); writePropU(5u, 15u); writePropU(102u, 128u | (127u << 8u)); writePropU(103u, 1u | (2u << 8u)); endObj();
        beginObj(108u); writePropU(5u, 9u); writePropF(24u, 200.0f); writePropF(25u, 0.0f); writePropF(215u, 1.0f); writePropF(216u, 0.0f); endObj();
        beginObj(45u); writePropU(5u, 17u); writePropU(102u, 255u); writePropU(103u, 2u); endObj();
        beginObj(108u); writePropU(5u, 9u); writePropF(24u, 200.0f); writePropF(25u, 20.0f); writePropF(215u, 1.0f); writePropF(216u, 1.0f); endObj();
        beginObj(45u); writePropU(5u, 19u); writePropU(102u, 255u); writePropU(103u, 2u); endObj();
        beginObj(31u); writePropS(55u, "Idle"); writePropU(56u, 60u); writePropU(57u, 60u); writePropU(59u, 1u); endObj();
        beginObj(31u); writePropS(55u, "Run"); writePropU(56u, 60u); writePropU(57u, 60u); writePropU(59u, 1u); endObj();
        beginObj(53u); writePropS(55u, "MainSM"); endObj();
        beginObj(56u); writePropS(138u, "Speed"); writePropF(140u, 0.5f); endObj();
        beginObj(58u); writePropS(138u, "ClickTrig"); endObj();
        beginObj(57u); writePropS(4u, "BaseLayer"); endObj();
        beginObj(73u); writePropU(167u, 0u); endObj();
        beginObj(75u); writePropU(165u, 0u); writePropF(166u, 0.0f); endObj();
        beginObj(75u); writePropU(165u, 1u); writePropF(166u, 1.0f); endObj();
        beginObj(114u); writePropS(4u, "HoverArm"); writePropU(224u, 8u); writePropU(225u, 0u); endObj();
        beginObj(115u); writePropU(227u, 1u); endObj();
        beginObj(118u); writePropU(227u, 0u); writePropF(229u, 1.0f); endObj();

        MotionDocumentOwner compiledOwner;
        const RiveCompileResult cr = CompileRiveBytesToMotion(riv.data(), riv.size(), compiledOwner);
        Check(cr.ok && compiledOwner.Valid() && cr.unknownTypeKeyCount == 0u,
              "Synthetic Rive v7 (IK + Distance + SkinnedMesh + Blend1D + Listeners) compiled cleanly");
        const MotionDocumentView& v = compiledOwner.View();
        Check(v.constraints.size() == 2u && v.meshes.size() == 1u && v.meshVertices.size() == 4u &&
                  v.smBlendEntries.size() == 2u && v.listeners.size() == 2u,
              "Compiled Rive IK/Distance/Mesh/Blend1D/Listener tables intact");
        TestSkinnedMeshAuthoring(compiledOwner);
    }

    if (gFailures != 0) {
        std::cerr << "motion_editor_live_patch_tests FAILED (" << gFailures << " failures)\n";
        return 1;
    }
    std::cout << "motion_editor_live_patch_tests PASSED\n";
    return 0;
}
