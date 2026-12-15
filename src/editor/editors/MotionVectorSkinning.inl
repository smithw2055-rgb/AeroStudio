namespace {

template<class T>
bool CompactSkinAuthoringPool(std::vector<T>& pool, const std::vector<aero::motion::Range32*>& refs) {
    std::vector<T> compact;
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> copied;
    for (auto* r : refs) {
        if (r->count == 0u) { *r = {}; continue; }
        if (r->offset > pool.size() || r->count > pool.size() - r->offset) return false;
        const auto key = std::make_pair(r->offset, r->count);
        const auto found = copied.find(key);
        if (found != copied.end()) {
            r->offset = found->second;
            continue;
        }
        const auto offset = static_cast<std::uint32_t>(compact.size());
        compact.insert(compact.end(), pool.begin() + r->offset, pool.begin() + r->offset + r->count);
        copied.emplace(key, offset);
        r->offset = offset;
    }
    pool = std::move(compact);
    return true;
}

aero::Matrix2D SkinAuthoringMatrix(const aero::motion::MotionMat2D& m) noexcept {
    return {m.m00, m.m01, m.m10, m.m11, m.tx, m.ty};
}

bool IsFiniteSkinMatrix(const aero::Matrix2D& m) noexcept {
    return std::isfinite(m.m00) && std::isfinite(m.m01) && std::isfinite(m.m10) &&
        std::isfinite(m.m11) && std::isfinite(m.tx) && std::isfinite(m.ty);
}

struct AutoSkinBone {
    std::uint32_t index = 0u;
    aero::Point start{};
    aero::Point end{};
    aero::Matrix2D inverseRest{};
    std::uint8_t slot = 0u;

    double DistanceSquared(aero::Point p) const noexcept {
        const double dx = static_cast<double>(end.x) - start.x;
        const double dy = static_cast<double>(end.y) - start.y;
        const double px = static_cast<double>(p.x) - start.x;
        const double py = static_cast<double>(p.y) - start.y;
        const double len2 = dx*dx + dy*dy;
        const double t = len2 > 1e-12 ? std::clamp((px*dx + py*dy)/len2, 0.0, 1.0) : 0.0;
        const double x = px - t*dx, y = py - t*dy;
        return x*x + y*y;
    }
};

} // namespace

bool MotionAuthoringController::SetVectorBoneBinding(std::uint32_t nodeLocalIdx, bool bind, std::string* outError) {
    using namespace aero::motion;
    const auto fail = [outError](const char* message) {
        if (outError) *outError = message;
        return false;
    };
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView()) return fail("Open an .amob vector document first.");
    const auto& view = cachedDocOwner_.View();
    // Bone palettes and node IDs are scoped to the selected artboard.

    const auto activeArtboard = ActiveArtboardIndex(); if (activeArtboard >= view.artboards.size()) return fail("Select a valid artboard.");
    const auto nodes = view.nodes.subspan(view.artboards[activeArtboard].nodesRange.offset, view.artboards[activeArtboard].nodesRange.count);
    if (nodeLocalIdx >= nodes.size() || nodes[nodeLocalIdx].kind != MotionNodeKind::Shape) {
        return fail("Select a vector shape to change its bone binding.");
    }

    std::vector<std::uint32_t> pathOwners{nodeLocalIdx};
    std::vector<bool> visited(nodes.size(), false);
    visited[nodeLocalIdx] = true;
    for (std::size_t i = 0u; i < pathOwners.size(); ++i) {
        const auto& n = nodes[pathOwners[i]];
        for (auto child : view.u32Indices.subspan(n.childrenRange.offset, n.childrenRange.count)) {
            const auto base = view.artboards[activeArtboard].nodesRange.offset;
            if (child >= base && child - base < nodes.size()) child -= base;
            if (child >= nodes.size() || visited[child]) continue;
            const auto kind = nodes[child].kind;
            if (kind == MotionNodeKind::Shape || kind == MotionNodeKind::NestedArtboard || kind == MotionNodeKind::ImageMesh) continue;
            visited[child] = true;
            pathOwners.push_back(child);
        }
    }

    std::vector<MotionMat2D> restMatrices;
    std::vector<AutoSkinBone> bones;
    const auto nodeBase = view.artboards[activeArtboard].nodesRange.offset;
    if (bind) {
        UnifiedMotionRuntime::ComputeArtboardNodeWorldMatrices(view, activeArtboard, {}, restMatrices);
        if (restMatrices.size() != nodes.size()) return fail("Could not resolve the rig's rest transforms.");
        for (std::uint32_t i = 0u; i < nodes.size(); ++i) {
            const auto& n = nodes[i];
            if (n.kind != MotionNodeKind::Bone || !std::isfinite(n.boneLength)) continue;
            const auto world = SkinAuthoringMatrix(restMatrices[i]);
            AutoSkinBone candidate{};
            if (!IsFiniteSkinMatrix(world) || !world.TryInvert(candidate.inverseRest) ||
                !IsFiniteSkinMatrix(candidate.inverseRest)) continue;
            candidate.index = nodeBase + i;
            candidate.start = world.TransformPoint({0.0f, 0.0f});
            candidate.end = world.TransformPoint({(std::max)(0.0f, n.boneLength), 0.0f});
            if (!std::isfinite(candidate.end.x) || !std::isfinite(candidate.end.y)) continue;
            if (bones.size() == 255u) return fail("Auto bind supports up to 255 bones in one artboard.");
            bones.push_back(candidate);
        }
        if (bones.empty()) return fail("Add at least one bone with a valid rest transform first.");
    }

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return fail("Could not snapshot the current animation.");
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(view, builder);
    bool changed = false;
    for (const auto owner : pathOwners) {
        auto& node = builder.nodes[nodeBase + owner];
        const auto originals = view.paths.subspan(node.pathsRange.offset, node.pathsRange.count);
        if (originals.empty()) continue;
        const auto first = static_cast<std::uint32_t>(builder.paths.size());
        bool ownerChanged = false;
        // Copy shared path/point storage before mutation so only the selected vector changes.
        for (auto path : originals) {
            const auto points = view.pathVertices.subspan(path.verticesRange.offset, path.verticesRange.count);
            if (path.kind == MotionPathKind::Points && points.size() >= 2u && (bind || path.skinBonesRange.count != 0u)) {
                const std::uint32_t vertexStart = static_cast<std::uint32_t>(builder.pathVertices.size());
                const std::uint32_t skinStart = static_cast<std::uint32_t>(builder.skinBones.size());
                aero::Matrix2D pathWorld{};
                if (bind) {
                    pathWorld = SkinAuthoringMatrix(restMatrices[owner]);
                    if (!IsFiniteSkinMatrix(pathWorld)) return fail("The selected path has an invalid rest transform.");
                    builder.skinBones.emplace_back(); // Palette slot 0: unweighted local path transform.
                    for (auto& bone : bones) bone.slot = 0u;
                }
                for (auto point : points) {
                    point.vertexFlags &= ~8u;
                    point.boneIndicesPacked = point.boneWeightsPacked = 0u;
                    point.inBoneIndicesPacked = point.inBoneWeightsPacked = 0u;
                    point.outBoneIndicesPacked = point.outBoneWeightsPacked = 0u;
                    if (bind) {
                        const auto worldPoint = pathWorld.TransformPoint({point.x, point.y});
                        if (!std::isfinite(worldPoint.x) || !std::isfinite(worldPoint.y)) {
                            return fail("The selected path has a non-finite point.");
                        }
                        AutoSkinBone* nearest = nullptr;
                        AutoSkinBone* second = nullptr;
                        double d0 = 0.0, d1 = 0.0;
                        for (auto& bone : bones) {
                            const double d = bone.DistanceSquared(worldPoint);
                            if (!nearest || d < d0) {
                                second = nearest; d1 = d0;
                                nearest = &bone; d0 = d;
                            } else if (!second || d < d1) {
                                second = &bone; d1 = d;
                            }
                        }
                        // Inverse-distance weights with integer normalization required by .amob.
                        const auto w0 = !second ? 255u : d0 + d1 <= 1e-12 ? 128u :
                            static_cast<std::uint32_t>(std::lround(255.0 * std::sqrt(d1) / (std::sqrt(d0) + std::sqrt(d1))));
                        const auto slot = [&](AutoSkinBone& bone) -> std::uint32_t {
                            if (bone.slot == 0u) {
                                const auto bindMatrix = aero::Matrix2D::Multiply(bone.inverseRest, pathWorld);
                                if (!IsFiniteSkinMatrix(bindMatrix)) return 0u;
                                bone.slot = static_cast<std::uint8_t>(builder.skinBones.size() - skinStart);
                                builder.skinBones.push_back({bone.index, 0u,
                                    {bindMatrix.m00, bindMatrix.m01, bindMatrix.m10, bindMatrix.m11, bindMatrix.tx, bindMatrix.ty}});
                            }
                            return bone.slot;
                        };
                        const auto a = slot(*nearest);
                        const auto b = second && w0 < 255u ? slot(*second) : 0u;
                        if (a == 0u || (w0 < 255u && b == 0u)) return fail("Could not calculate the path's bone bind transform.");
                        point.vertexFlags |= 8u;
                        point.boneIndicesPacked = a | (b << 8);
                        point.boneWeightsPacked = w0 | ((255u - w0) << 8);
                        // Zero handle weights tell the renderer to follow this vertex's blend.
                    }
                    builder.pathVertices.push_back(point);
                }
                path.verticesRange.offset = vertexStart;
                path.skinBonesRange = bind
                    ? Range32{skinStart, static_cast<std::uint32_t>(builder.skinBones.size()) - skinStart} : Range32{};
                ownerChanged = true;
            }
            builder.paths.push_back(path);
        }
        if (ownerChanged) {
            node.pathsRange.offset = first;
            changed = true;
        } else {
            builder.paths.resize(first);
        }
    }
    if (!changed) return fail(bind ? "Draw a point-based vector path with the pen before binding."
                                  : "The selected vector has no bone binding to remove.");

    // Rebind/unbind must not leak orphan paths, vertices or bone palettes into the saved file.
    std::vector<Range32*> refs;
    for (auto& n : builder.nodes) refs.push_back(&n.pathsRange);
    if (!CompactSkinAuthoringPool(builder.paths, refs)) return fail("The document contains an invalid path range.");
    refs.clear();
    for (auto& path : builder.paths) refs.push_back(&path.verticesRange);
    if (!CompactSkinAuthoringPool(builder.pathVertices, refs)) return fail("The document contains an invalid vector point range.");
    refs.clear();
    for (auto& path : builder.paths) refs.push_back(&path.skinBonesRange);
    for (auto& mesh : builder.meshes) refs.push_back(&mesh.skinBonesRange);
    if (!CompactSkinAuthoringPool(builder.skinBones, refs)) return fail("The document contains an invalid bone palette.");

    std::vector<std::uint8_t> afterBytes;
    if (!builder.BuildAmobBytes(afterBytes, outError)) return false;
    if (!RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return fail("Could not refresh the animation with the new bone binding.");
    }
    return CommitAmobSnapshotChange(bind ? "Auto Bind Vector to Bones" : "Remove Vector Bone Binding",
                                    std::move(beforeBytes), std::move(afterBytes));
}

std::vector<MotionAuthoringController::MotionVertexWeight> MotionAuthoringController::GetVectorVertexWeights(
    std::uint32_t nodeIndex, std::uint32_t pathIndex, std::uint32_t vertexIndex) const {
    using namespace aero::motion;
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView()) return {};
    const auto& doc = cachedDocOwner_.View();
    const auto art = ActiveArtboardIndex();
    if (art >= doc.artboards.size()) return {};
    const auto range = doc.artboards[art].nodesRange;
    const auto nodes = doc.nodes.subspan(range.offset, range.count);
    if (nodeIndex >= nodes.size()) return {};
    const auto paths = doc.paths.subspan(nodes[nodeIndex].pathsRange.offset,nodes[nodeIndex].pathsRange.count);
    if (pathIndex >= paths.size() || paths[pathIndex].kind != MotionPathKind::Points) return {};
    const auto& path = paths[pathIndex];
    const auto verts = doc.pathVertices.subspan(path.verticesRange.offset,path.verticesRange.count);
    const auto palette = doc.skinBones.subspan(path.skinBonesRange.offset,path.skinBonesRange.count);
    if (vertexIndex >= verts.size() || palette.size() < 2u || palette.size() > 256u) return {};
    const auto& v = verts[vertexIndex];
    std::vector<MotionVertexWeight> out;
    for (std::uint32_t i = 0u; i < palette.size(); ++i) {
        const auto raw = palette[i].boneNodeIdx;
        const auto local = raw >= range.offset && raw - range.offset < range.count
            ? raw - range.offset : MOTION_EDITOR_INVALID_INDEX;
        out.push_back({i,local,0.0f});
    }
    float sum = 0.0f;
    for (unsigned shift = 0u; shift < 32u; shift += 8u) {
        const auto slot = (v.boneIndicesPacked >> shift) & 255u;
        const auto weight = float((v.boneWeightsPacked >> shift) & 255u);
        if (slot < out.size()) { out[slot].weight += weight; sum += weight; }
    }
    if (sum > 0.0f) for (auto& entry : out) entry.weight /= sum;
    else out[0].weight = 1.0f;
    return out;
}

bool MotionAuthoringController::SetVectorVertexWeight(std::uint32_t nodeIndex, std::uint32_t pathIndex,
    std::uint32_t vertexIndex, std::uint32_t paletteIndex, float normalizedWeight) {
    using namespace aero::motion;
    if (!std::isfinite(normalizedWeight) || normalizedWeight < 0.0f || normalizedWeight > 1.0f || liveDragActive_) return false;
    auto entries = GetVectorVertexWeights(nodeIndex,pathIndex,vertexIndex);
    if (paletteIndex >= entries.size() || (paletteIndex && entries[paletteIndex].boneNodeIndex == MOTION_EDITOR_INVALID_INDEX)) return false;
    const auto& doc = cachedDocOwner_.View();
    const auto node = doc.artboards[ActiveArtboardIndex()].nodesRange.offset + nodeIndex;
    const auto paths = doc.nodes[node].pathsRange;
    const auto& original = doc.paths[paths.offset + pathIndex];
    const auto verts = doc.pathVertices.subspan(original.verticesRange.offset,original.verticesRange.count);
    const auto& point = verts[vertexIndex];
    const auto chosen = static_cast<unsigned>(std::lround(255.0f * normalizedWeight));
    entries.erase(entries.begin()+paletteIndex);
    entries.erase(std::remove_if(entries.begin(),entries.end(),[](const auto& e) {return e.weight <= 0.0f;}),entries.end());
    std::sort(entries.begin(),entries.end(),[](const auto& a,const auto& b) {
        return a.weight == b.weight ? a.paletteIndex < b.paletteIndex : a.weight > b.weight;
    });
    if (entries.size() > (chosen ? 3u : 4u)) entries.resize(chosen ? 3u : 4u);
    if (entries.empty()) entries.push_back({paletteIndex == 0u ? 1u : 0u,MOTION_EDITOR_INVALID_INDEX,1.0f});
    float sum = 0.0f;
    for (const auto& e : entries) sum += e.weight;
    std::uint32_t indices = 0u, weights = 0u;
    unsigned component = 0u, remaining = 255u-chosen;
    const auto pack = [&](unsigned slot,unsigned weight) {
        if (!weight) return;
        indices |= slot << (8u*component);
        weights |= weight << (8u*component++);
    };
    pack(paletteIndex,chosen);
    for (std::size_t i = 0u; i < entries.size(); ++i) {
        const auto n = i+1u == entries.size() ? remaining :
            (std::min)(remaining, static_cast<unsigned>(std::floor(float(255u-chosen)*entries[i].weight/sum)));
        pack(entries[i].paletteIndex,n);
        remaining -= n;
    }
    if (point.boneIndicesPacked == indices && point.boneWeightsPacked == weights) return true;

    std::vector<std::uint8_t> before, after;
    if (!CaptureAmobSnapshot(before)) return false;
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc,builder);
    builder.nodes[node].pathsRange.offset = static_cast<std::uint32_t>(builder.paths.size());
    const auto oldPaths = doc.paths.subspan(paths.offset,paths.count);
    builder.paths.insert(builder.paths.end(),oldPaths.begin(),oldPaths.end());
    auto& edited = builder.paths[builder.nodes[node].pathsRange.offset + pathIndex];
    edited.verticesRange.offset = static_cast<std::uint32_t>(builder.pathVertices.size());
    builder.pathVertices.insert(builder.pathVertices.end(),verts.begin(),verts.end());
    auto& v = builder.pathVertices[edited.verticesRange.offset + vertexIndex];
    v.vertexFlags |= 8u;
    v.boneIndicesPacked = indices;
    v.boneWeightsPacked = weights;
    // Respect authored independent handle weights and preserve the original bind palette.
    std::vector<Range32*> refs;
    for (auto& n : builder.nodes) refs.push_back(&n.pathsRange);
    if (!CompactSkinAuthoringPool(builder.paths,refs)) return false;
    refs.clear();
    for (auto& path : builder.paths) refs.push_back(&path.verticesRange);
    if (!CompactSkinAuthoringPool(builder.pathVertices,refs) || !builder.BuildAmobBytes(after,nullptr)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    return CommitAmobSnapshotChange("Set Vector Point Weight",std::move(before),std::move(after));
}
