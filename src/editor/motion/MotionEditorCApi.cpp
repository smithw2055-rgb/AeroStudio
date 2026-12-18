#include "aero_studio/motion/MotionLiveEditSession.hpp"

#include "aero/motion/MotionBinaryCodec.hpp"
#include "aero/motion/MotionVisualExtension.hpp"
#include "aero_studio/motion/RiveToMotionCompiler.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace aero::motion;

thread_local std::string gLastMotionEditorError;

motion_editor_result_t SetErr(motion_editor_result_t code, std::string_view msg) {
    gLastMotionEditorError.assign(msg.data(), msg.size());
    return code;
}

void ClearErr() {
    gLastMotionEditorError.clear();
}

template <std::size_t N>
void CopyStrFixed(char (&dst)[N], std::string_view src) noexcept {
    static_assert(N > 0u);
    const std::size_t n = std::min(src.size(), N - 1u);
    if (n > 0u) {
        std::memcpy(dst, src.data(), n);
    }
    dst[n] = '\0';
}

bool ReadFileToBytes(const char* filePath, std::vector<std::uint8_t>& outBytes) {
    outBytes.clear();
    if (!filePath || filePath[0] == '\0') {
        return false;
    }
    std::filesystem::path resolvedPath;
    try {
        resolvedPath = std::filesystem::u8path(filePath);
    } catch (...) {
        resolvedPath = std::filesystem::path(filePath);
    }
    std::ifstream ifs(resolvedPath, std::ios::binary | std::ios::ate);
    if (!ifs) {
        std::ifstream fallbackIfs(std::filesystem::path(filePath), std::ios::binary | std::ios::ate);
        if (!fallbackIfs) {
            return false;
        }
        const std::streamoff sz = fallbackIfs.tellg();
        if (sz <= 0 || sz > 64 * 1024 * 1024) {
            return false;
        }
        outBytes.resize(static_cast<std::size_t>(sz));
        fallbackIfs.seekg(0, std::ios::beg);
        return static_cast<bool>(fallbackIfs.read(reinterpret_cast<char*>(outBytes.data()), sz));
    }
    const std::streamoff sz = ifs.tellg();
    if (sz <= 0 || sz > 64 * 1024 * 1024) {
        return false;
    }
    outBytes.resize(static_cast<std::size_t>(sz));
    ifs.seekg(0, std::ios::beg);
    return static_cast<bool>(ifs.read(reinterpret_cast<char*>(outBytes.data()), sz));
}

void UnpackDocumentViewToBuilder(const MotionDocumentView& v, MotionDocumentBuilder& out) {
    out = MotionDocumentBuilder{};
    auto reIntern = [&](const StrRef32& r) -> StrRef32 {
        return out.InternString(v.ResolveString(r));
    };

    out.u32Indices.assign(v.u32Indices.begin(), v.u32Indices.end());

    out.artboards.assign(v.artboards.begin(), v.artboards.end());
    for (auto& a : out.artboards) a.name = reIntern(a.name);

    out.nodes.assign(v.nodes.begin(), v.nodes.end());
    for (auto& n : out.nodes) n.name = reIntern(n.name);

    out.paths.assign(v.paths.begin(), v.paths.end());
    out.pathVertices.assign(v.pathVertices.begin(), v.pathVertices.end());
    out.skinBones.assign(v.skinBones.begin(), v.skinBones.end());
    out.clipRefs.assign(v.clipRefs.begin(), v.clipRefs.end());
    out.paints.assign(v.paints.begin(), v.paints.end());
    out.paintStops.assign(v.paintStops.begin(), v.paintStops.end());
    out.paintTrims.assign(v.paintTrims.begin(), v.paintTrims.end());

    out.clips.assign(v.clips.begin(), v.clips.end());
    for (auto& c : out.clips) c.name = reIntern(c.name);

    out.tracks.assign(v.tracks.begin(), v.tracks.end());
    for (auto& t : out.tracks) t.targetPathOverride = reIntern(t.targetPathOverride);

    out.keyFrames.assign(v.keyFrames.begin(), v.keyFrames.end());

    out.eventKeys.assign(v.eventKeys.begin(), v.eventKeys.end());
    for (auto& e : out.eventKeys) {
        e.name = reIntern(e.name);
        e.stringArg = reIntern(e.stringArg);
    }

    out.stateMachines.assign(v.stateMachines.begin(), v.stateMachines.end());
    for (auto& sm : out.stateMachines) sm.name = reIntern(sm.name);

    out.smInputs.assign(v.smInputs.begin(), v.smInputs.end());
    for (auto& in : out.smInputs) in.name = reIntern(in.name);

    out.smLayers.assign(v.smLayers.begin(), v.smLayers.end());
    for (auto& ly : out.smLayers) ly.name = reIntern(ly.name);

    out.smStates.assign(v.smStates.begin(), v.smStates.end());
    for (auto& st : out.smStates) st.name = reIntern(st.name);

    out.smTransitions.assign(v.smTransitions.begin(), v.smTransitions.end());
    out.smConditions.assign(v.smConditions.begin(), v.smConditions.end());
    out.smBlendEntries.assign(v.smBlendEntries.begin(), v.smBlendEntries.end());

    // Extension tables
    out.meshes.assign(v.meshes.begin(), v.meshes.end());
    for (auto& m : out.meshes) m.imageAssetUri = reIntern(m.imageAssetUri);
    out.meshVertices.assign(v.meshVertices.begin(), v.meshVertices.end());
    out.meshIndices.assign(v.meshIndices.begin(), v.meshIndices.end());

    out.slots.assign(v.slots.begin(), v.slots.end());
    for (auto& s : out.slots) s.name = reIntern(s.name);

    out.colliders.assign(v.colliders.begin(), v.colliders.end());
    for (auto& c : out.colliders) c.name = reIntern(c.name);

    out.constraints.assign(v.constraints.begin(), v.constraints.end());
    out.physics.assign(v.physics.begin(), v.physics.end());
    out.listeners.assign(v.listeners.begin(), v.listeners.end());
    for (auto& l : out.listeners) l.name = reIntern(l.name);

    out.viewModels.assign(v.viewModels.begin(), v.viewModels.end());
    for (auto& vm : out.viewModels) vm.name = reIntern(vm.name);

    out.vmFields.assign(v.vmFields.begin(), v.vmFields.end());
    for (auto& f : out.vmFields) f.name = reIntern(f.name);

    out.bindings.assign(v.bindings.begin(), v.bindings.end());
    out.texts.assign(v.texts.begin(), v.texts.end());
    out.textPaths.assign(v.textPaths.begin(), v.textPaths.end());
    for (auto& text : out.texts) {
        text.text = reIntern(text.text);
        text.fontFamily = reIntern(text.fontFamily);
    }

    out.spriteFrames.assign(v.spriteFrames.begin(), v.spriteFrames.end());
    for (auto& sf : out.spriteFrames) {
        sf.textureUri = reIntern(sf.textureUri);
        sf.sliceName = reIntern(sf.sliceName);
    }

    out.clipGroups.assign(v.clipGroups.begin(), v.clipGroups.end());
    for (auto& cg : out.clipGroups) {
        cg.groupName = reIntern(cg.groupName);
    }
}

template <typename T>
bool PatchSectionElementInPlace(
    std::vector<std::uint8_t>& amobBytes,
    std::uint32_t sectionTag,
    std::uint32_t elemIndex,
    const T& value) noexcept {
    if (amobBytes.size() < sizeof(AmobHeader)) {
        return false;
    }
    AmobHeader hdr{};
    std::memcpy(&hdr, amobBytes.data(), sizeof(AmobHeader));
    if (hdr.magic != kAmobMagic || hdr.version != kAmobVersion) {
        return false;
    }
    const std::uint64_t totalSecs = static_cast<std::uint64_t>(hdr.coreSectionCount) + hdr.extSectionCount;
    const std::uint64_t dirEnd = hdr.sectionDirOffset + totalSecs * sizeof(AmobSectionEntry);
    if (dirEnd > amobBytes.size()) {
        return false;
    }
    for (std::uint64_t i = 0u; i < totalSecs; ++i) {
        AmobSectionEntry sec{};
        std::memcpy(&sec, amobBytes.data() + hdr.sectionDirOffset + i * sizeof(AmobSectionEntry), sizeof(sec));
        if (sec.tag != sectionTag) {
            continue;
        }
        if (elemIndex >= sec.elementCount) {
            return false;
        }
        const std::uint64_t off = sec.payloadOffset + static_cast<std::uint64_t>(elemIndex) * sizeof(T);
        if (off + sizeof(T) > amobBytes.size() ||
            static_cast<std::uint64_t>(elemIndex + 1u) * sizeof(T) > sec.byteSize) {
            return false;
        }
        std::memcpy(amobBytes.data() + off, &value, sizeof(T));
        return true;
    }
    return false;
}

class ScrubPoseSink final : public IMotionPropertySink {
public:
    explicit ScrubPoseSink(std::vector<motion_editor_node_pose_t>& poses)
        : poses_(poses) {}

    void ApplySample(MotionInstanceHandle, const MotionPropertySample& s) override {
        if (s.targetNodeIdx >= poses_.size()) {
            return;
        }
        motion_editor_node_pose_t& p = poses_[s.targetNodeIdx];
        const float w = std::clamp(s.blendWeight, 0.0f, 1.0f);
        auto blendScalar = [w](float cur, float next) {
            return (w >= 0.999f) ? next : (cur + (next - cur) * w);
        };
        switch (s.prop) {
            case MotionPropTarget::X: p.x = blendScalar(p.x, s.scalarValue); break;
            case MotionPropTarget::Y: p.y = blendScalar(p.y, s.scalarValue); break;
            case MotionPropTarget::RotationRad: p.rotation_rad = blendScalar(p.rotation_rad, s.scalarValue); break;
            case MotionPropTarget::ScaleX: p.scale_x = blendScalar(p.scale_x, s.scalarValue); break;
            case MotionPropTarget::ScaleY: p.scale_y = blendScalar(p.scale_y, s.scalarValue); break;
            case MotionPropTarget::Opacity: p.opacity = std::clamp(blendScalar(p.opacity, s.scalarValue), 0.0f, 1.0f); break;
            case MotionPropTarget::Hidden: p.hidden = (s.scalarValue >= 0.5f) ? 1u : 0u; break;
            case MotionPropTarget::FillColor:
                p.fill_color_rgba = p.has_fill_override
                    ? UnifiedMotionRuntime::LerpColorRgba(p.fill_color_rgba, s.rgbaValue, w)
                    : s.rgbaValue;
                p.has_fill_override = 1u;
                break;
            case MotionPropTarget::StrokeColor:
                p.stroke_color_rgba = p.has_stroke_override
                    ? UnifiedMotionRuntime::LerpColorRgba(p.stroke_color_rgba, s.rgbaValue, w)
                    : s.rgbaValue;
                p.has_stroke_override = 1u;
                break;
            case MotionPropTarget::StrokeWidth:
                p.stroke_width = p.has_stroke_width_override
                    ? blendScalar(p.stroke_width, s.scalarValue)
                    : s.scalarValue;
                p.has_stroke_width_override = 1u;
                break;
            default:
                break;
        }
    }

private:
    std::vector<motion_editor_node_pose_t>& poses_;
};

} // namespace

struct motion_editor_session_s {
    std::mutex mutex;

    // Standalone owned runtime OR attached external runtime (zero core invasion)
    UnifiedMotionRuntime ownedRuntime;
    MotionInstanceHandle ownedHandle{};

    UnifiedMotionRuntime* externalRuntime = nullptr;
    MotionInstanceHandle externalHandle{};
    aero::VisualWorld* externalWorld = nullptr;
    aero::VisualNodeId externalNodeId{};

    // Editable document mirror + CoW 64B-aligned live AMOB buffer
    MotionDocumentBuilder builder;
    std::vector<std::uint8_t> liveAmobBytes;
    uint32_t ClipGlobal(uint32_t local) const noexcept {
        if (artboardIdx>=builder.artboards.size()) return kMotionInvalidIndex;
        const auto range=builder.artboards[artboardIdx].clipsRange;
        return local<range.count ? range.offset+local : kMotionInvalidIndex;
    }
    uint32_t LayerGlobal(uint32_t local) const noexcept {
        if (stateMachineIdx>=builder.stateMachines.size()) return kMotionInvalidIndex;
        const auto range=builder.stateMachines[stateMachineIdx].layersRange;
        return local<range.count ? range.offset+local : kMotionInvalidIndex;
    }
    bool loaded = false;
    std::uint32_t artboardIdx = 0u;
    std::uint32_t stateMachineIdx = kMotionInvalidIndex;
    std::uint64_t patchRevision = 0u;
    bool inLiveDrag = false;
    bool dragMutated = false;

    UnifiedMotionRuntime* ActiveRuntime() noexcept {
        return externalRuntime ? externalRuntime : &ownedRuntime;
    }
    const UnifiedMotionRuntime* ActiveRuntime() const noexcept {
        return externalRuntime ? externalRuntime : &ownedRuntime;
    }
    MotionInstanceHandle ActiveHandle() const noexcept {
        return externalRuntime ? externalHandle : ownedHandle;
    }
    bool IsAttachedLive() const noexcept {
        return externalRuntime != nullptr && externalHandle.IsValid();
    }

    bool CommitBytesToRuntime(const std::vector<std::uint8_t>& bytes, bool preserveLiveState, std::string* outErr = nullptr) {
        auto owner = std::make_shared<MotionDocumentOwner>();
        if (!DecodeAmobOwned(bytes.data(), bytes.size(), *owner, outErr) || !owner->Valid()) {
            return false;
        }
        const auto& selectedView=owner->View();
        if (artboardIdx>=selectedView.artboards.size()) artboardIdx=0u;
        if (artboardIdx<selectedView.artboards.size()) {
            const auto& ab=selectedView.artboards[artboardIdx];
            const auto r=ab.stateMachinesRange;
            const auto valid=[&](uint32_t i) {return i>=r.offset && i-r.offset<r.count && i<selectedView.stateMachines.size();};
            if (!valid(stateMachineIdx)) stateMachineIdx=valid(ab.defaultStateMachineIdx) ? ab.defaultStateMachineIdx :
                (r.count>0u ? r.offset : kMotionInvalidIndex);
        }
        UnifiedMotionRuntime* rt = ActiveRuntime();
        MotionInstanceHandle h = ActiveHandle();
        if (preserveLiveState && rt && h.IsValid() && rt->IsAlive(h)) {
            if (!rt->SwapDocument(h, owner)) {
                if (outErr) *outErr = "UnifiedMotionRuntime::SwapDocument failed";
                return false;
            }
        } else {
            if (externalRuntime) {
                if (!externalRuntime->SwapDocument(externalHandle, owner)) {
                    if (outErr) *outErr = "Failed to swap document on attached external runtime";
                    return false;
                }
            } else {
                if (ownedHandle.IsValid()) {
                    ownedRuntime.DestroyInstanceDeferred(ownedHandle);
                    ownedRuntime.FlushDeferredDestroys();
                }
                const MotionDocumentView& v = owner->View();
                const std::uint32_t effAb = (artboardIdx < v.artboards.size()) ? artboardIdx : 0u;
                std::uint32_t effSm = stateMachineIdx;
                if (effSm == kMotionInvalidIndex && effAb < v.artboards.size()) {
                    effSm = v.artboards[effAb].defaultStateMachineIdx;
                }
                ownedHandle = ownedRuntime.CreateInstance(owner, effAb, effSm);
                if (!ownedHandle.IsValid()) {
                    if (outErr) *outErr = "UnifiedMotionRuntime::CreateInstance failed";
                    return false;
                }
            }
        }

        if (externalWorld && externalNodeId.IsValid()) {
            externalWorld->MarkDirty(externalNodeId, aero::VisualDirty_Visual);
        }
        if (inLiveDrag) {
            dragMutated = true;
        } else {
            ++patchRevision;
        }
        return true;
    }

    bool RebuildAndSwapFromBuilder(std::string* outErr = nullptr) {
        std::vector<std::uint8_t> newBytes;
        if (!builder.BuildAmobBytes(newBytes, outErr)) {
            return false;
        }
        if (!CommitBytesToRuntime(newBytes, true, outErr)) {
            return false;
        }
        liveAmobBytes = std::move(newBytes);
        return true;
    }
};

namespace aero::motion {

bool AttachMotionEditorToRuntime(
    motion_editor_session_t session,
    UnifiedMotionRuntime* runtime,
    MotionInstanceHandle handle) noexcept {
    if (!session || !runtime || !runtime->IsAlive(handle)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(session->mutex);
    session->externalRuntime = runtime;
    session->externalHandle = handle;
    session->externalWorld = nullptr;
    session->externalNodeId = {};
    const auto ab=runtime->GetArtboardIndex(handle);
    const auto sm=runtime->GetStateMachineIndex(handle);
    if (ab!=session->artboardIdx || sm!=kMotionInvalidIndex) session->stateMachineIdx=sm;
    session->artboardIdx=ab;

    if (const MotionDocumentView* v = runtime->GetDocumentView(handle)) {
        UnpackDocumentViewToBuilder(*v, session->builder);
        std::vector<std::uint8_t> bytes;
        if (session->builder.BuildAmobBytes(bytes, nullptr)) {
            session->liveAmobBytes = std::move(bytes);
            session->loaded = true;
        }
    }
    return session->loaded;
}

MotionInstanceHandle ResolveMotionEditorInstance(
    const VisualWorld& world, VisualNodeId nodeId) noexcept {
    const auto* ext = GetMotionExtension(world);
    const auto* node = world.GetNode(nodeId);
    if (!ext || !node || !ext->IsOwnedSceneNode(*node)) return {};
    const auto* runtime = ext->RuntimeIfCreated();
    const MotionInstanceHandle handle{node->extensionInstanceIndex, node->extensionInstanceGen};
    return runtime && runtime->IsAlive(handle) ? handle : MotionInstanceHandle{};
}

bool AttachMotionEditorToVisualNode(
    motion_editor_session_t session,
    VisualWorld* world,
    VisualNodeId motionNodeId) noexcept {
    if (!session || !world) {
        return false;
    }
    const auto handle = ResolveMotionEditorInstance(*world, motionNodeId);
    if (!AttachMotionEditorToRuntime(session, MotionRuntimeIfCreated(*world), handle)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(session->mutex);
    session->externalWorld = world;
    session->externalNodeId = motionNodeId;
    return true;
}

void DetachMotionEditor(motion_editor_session_t session) noexcept {
    if (!session) return;
    std::lock_guard<std::mutex> lock(session->mutex);
    session->externalRuntime = nullptr;
    session->externalHandle = {};
    session->externalWorld = nullptr;
    session->externalNodeId = {};
}

} // namespace aero::motion

extern "C" {

uint32_t MotionEditor_ApiVersion(void) {
    return MOTION_EDITOR_C_API_VERSION;
}

const char* MotionEditor_GetLastError(void) {
    return gLastMotionEditorError.c_str();
}

motion_editor_session_t MotionEditor_CreateSession(void) {
    ClearErr();
    return new motion_editor_session_s();
}

void MotionEditor_DestroySession(motion_editor_session_t session) {
    delete session;
}

motion_editor_result_t MotionEditor_CreateBlankDocument(
    motion_editor_session_t session,
    const char* artboard_name,
    float width,
    float height) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);

    const float abW = std::max(32.0f, width);
    const float abH = std::max(32.0f, height);
    const char* abName = (artboard_name && artboard_name[0] != '\0') ? artboard_name : "MainArtboard";

    MotionDocumentBuilder b{};
    // Nodes: 0=Artboard Root, 1=Body (Shape), 2=Arm (Bone)
    MotionNodeDef rootNd{};
    rootNd.name = b.InternString(abName);
    rootNd.kind = MotionNodeKind::Group;
    rootNd.parentNodeIdx = kMotionInvalidIndex;
    rootNd.childrenRange = {0u, 1u};
    b.nodes.push_back(rootNd);

    // Body Shape (rounded rect with accent fill)
    MotionPathDef bodyPath{};
    bodyPath.kind = MotionPathKind::Rectangle;
    bodyPath.closed = 1u;
    bodyPath.width = std::min(abW, abH) * 0.28f;
    bodyPath.height = std::min(abW, abH) * 0.28f;
    bodyPath.originX = 0.5f;
    bodyPath.originY = 0.5f;
    bodyPath.radiusTL = bodyPath.radiusTR = bodyPath.radiusBR = bodyPath.radiusBL = 12.0f;
    b.paths.push_back(bodyPath);

    MotionPaintDef bodyFill{};
    bodyFill.style = MotionPaintStyle::Solid;
    bodyFill.enabled = 1u;
    bodyFill.isStroke = 0u;
    bodyFill.solidArgb = 0xFF3A86FFu;
    bodyFill.opacity = 1.0f;
    b.paints.push_back(bodyFill);

    MotionNodeDef bodyNd{};
    bodyNd.name = b.InternString("Body");
    bodyNd.kind = MotionNodeKind::Shape;
    bodyNd.parentNodeIdx = 0u;
    bodyNd.x = abW * 0.5f;
    bodyNd.y = abH * 0.5f;
    bodyNd.pathsRange = {0u, 1u};
    bodyNd.paintsRange = {0u, 1u};
    bodyNd.childrenRange = {1u, 1u};
    b.nodes.push_back(bodyNd);

    MotionNodeDef armNd{};
    armNd.name = b.InternString("ArmBone");
    armNd.kind = MotionNodeKind::Bone;
    armNd.parentNodeIdx = 1u;
    armNd.x = bodyPath.width * 0.5f;
    armNd.y = 0.0f;
    armNd.boneLength = bodyPath.width * 0.45f;
    b.nodes.push_back(armNd);

    // u32Indices: [0]=Body child of Root, [1]=Arm child of Body, [2]=renderOrder(Body)
    b.u32Indices.push_back(1u);
    b.u32Indices.push_back(2u);
    b.u32Indices.push_back(1u);

    // Starter Clip 0: Idle (1.0s Loop) with 2 tracks: Body.X and ArmBone.Rotation
    MotionKeyFrameDef k0{}; k0.timeSec = 0.0f; k0.scalarValue = abW * 0.5f; k0.interpKind = MotionInterpKind::CubicBezier;
    MotionKeyFrameDef k1{}; k1.timeSec = 0.5f; k1.scalarValue = abW * 0.5f + 24.0f; k1.interpKind = MotionInterpKind::CubicBezier;
    MotionKeyFrameDef k2{}; k2.timeSec = 1.0f; k2.scalarValue = abW * 0.5f; k2.interpKind = MotionInterpKind::Linear;
    b.keyFrames.push_back(k0);
    b.keyFrames.push_back(k1);
    b.keyFrames.push_back(k2);

    MotionKeyFrameDef r0{}; r0.timeSec = 0.0f; r0.scalarValue = 0.0f; r0.interpKind = MotionInterpKind::CubicBezier;
    MotionKeyFrameDef r1{}; r1.timeSec = 0.5f; r1.scalarValue = 0.45f; r1.interpKind = MotionInterpKind::CubicBezier;
    MotionKeyFrameDef r2{}; r2.timeSec = 1.0f; r2.scalarValue = 0.0f; r2.interpKind = MotionInterpKind::Linear;
    b.keyFrames.push_back(r0);
    b.keyFrames.push_back(r1);
    b.keyFrames.push_back(r2);

    MotionTrackDef trX{};
    trX.targetNodeIdx = 1u;
    trX.propTarget = MotionPropTarget::X;
    trX.valueKind = MotionTrackValueKind::Float;
    trX.keyFramesRange = {0u, 3u};
    b.tracks.push_back(trX);

    MotionTrackDef trRot{};
    trRot.targetNodeIdx = 2u;
    trRot.propTarget = MotionPropTarget::RotationRad;
    trRot.valueKind = MotionTrackValueKind::Float;
    trRot.keyFramesRange = {3u, 3u};
    b.tracks.push_back(trRot);

    MotionClipDef idleClip{};
    idleClip.name = b.InternString("Idle");
    idleClip.fps = 60.0f;
    idleClip.speed = 1.0f;
    idleClip.workStartSec = 0.0f;
    idleClip.workEndSec = 1.0f;
    idleClip.durationSec = 1.0f;
    idleClip.loopMode = MotionLoopMode::Loop;
    idleClip.tracksRange = {0u, 2u};
    b.clips.push_back(idleClip);

    // Starter StateMachine: Base Layer with Entry -> Idle -> Action (via Trigger_Action)
    MotionSmInputDef inTrig{};
    inTrig.name = b.InternString("Trigger_Action");
    inTrig.kind = MotionSmInputKind::Trigger;
    inTrig.defaultValue = 0.0f;
    b.smInputs.push_back(inTrig);

    MotionSmInputDef inBool{};
    inBool.name = b.InternString("IsActive");
    inBool.kind = MotionSmInputKind::Bool;
    inBool.defaultValue = 0.0f;
    b.smInputs.push_back(inBool);

    MotionSmConditionDef condTrig{};
    condTrig.inputIdx = 0u;
    condTrig.op = MotionSmCondOp::TriggerFired;
    condTrig.threshold = 0.0f;
    b.smConditions.push_back(condTrig);

    MotionSmTransitionDef trEntryToIdle{};
    trEntryToIdle.toStateIdx = 1u;
    trEntryToIdle.durationSec = 0.0f;
    trEntryToIdle.flags = 4u;
    b.smTransitions.push_back(trEntryToIdle);

    MotionSmTransitionDef trIdleToAction{};
    trIdleToAction.toStateIdx = 2u;
    trIdleToAction.durationSec = 0.15f;
    trIdleToAction.flags = 4u;
    trIdleToAction.conditionsRange = {0u, 1u};
    b.smTransitions.push_back(trIdleToAction);

    MotionSmStateDef stEntry{};
    stEntry.name = b.InternString("Entry");
    stEntry.kind = MotionSmStateKind::Entry;
    stEntry.transitionsRange = {0u, 1u};
    b.smStates.push_back(stEntry);

    MotionSmStateDef stIdle{};
    stIdle.name = b.InternString("Idle");
    stIdle.kind = MotionSmStateKind::Clip;
    stIdle.clipIdx = 0u;
    stIdle.transitionsRange = {1u, 1u};
    b.smStates.push_back(stIdle);

    MotionSmStateDef stAction{};
    stAction.name = b.InternString("Action");
    stAction.kind = MotionSmStateKind::Clip;
    stAction.clipIdx = 0u;
    b.smStates.push_back(stAction);

    MotionSmLayerDef layer{};
    layer.name = b.InternString("Base");
    layer.entryStateIdx = 0u;
    layer.defaultWeight = 1.0f;
    layer.statesRange = {0u, 3u};
    b.smLayers.push_back(layer);

    MotionStateMachineDef sm{};
    sm.name = b.InternString("MainSM");
    sm.inputsRange = {0u, 2u};
    sm.layersRange = {0u, 1u};
    b.stateMachines.push_back(sm);

    MotionArtboardDef ab{};
    ab.name = b.InternString(abName);
    ab.width = abW;
    ab.height = abH;
    ab.nodesRange = {0u, 3u};
    ab.renderOrderRange = {2u, 1u};
    ab.clipsRange = {0u, 1u};
    ab.stateMachinesRange = {0u, 1u};
    ab.defaultStateMachineIdx = 0u;
    ab.defaultClipIdx = 0u;
    b.artboards.push_back(ab);

    std::vector<std::uint8_t> canonical;
    std::string err;
    if (!b.BuildAmobBytes(canonical, &err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    session->builder = std::move(b);
    session->artboardIdx = 0u;
    session->stateMachineIdx = 0u;
    if (!session->CommitBytesToRuntime(canonical, false, &err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    session->liveAmobBytes = std::move(canonical);
    session->loaded = true;
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_LoadAmobBytes(
    motion_editor_session_t session,
    const void* data,
    size_t byte_size,
    uint32_t artboard_idx,
    uint32_t state_machine_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!data || byte_size < sizeof(AmobHeader)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "invalid AMOB byte buffer");
    }
    std::lock_guard<std::mutex> lock(session->mutex);

    MotionDocumentOwner tmpOwner;
    std::string err;
    if (!DecodeAmobOwned(data, byte_size, tmpOwner, &err) || !tmpOwner.Valid()) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err.empty() ? "AMOB decode failed" : err);
    }

    session->artboardIdx = artboard_idx;
    session->stateMachineIdx = state_machine_idx;
    UnpackDocumentViewToBuilder(tmpOwner.View(), session->builder);

    std::vector<std::uint8_t> canonical;
    if (!session->builder.BuildAmobBytes(canonical, &err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    if (!session->CommitBytesToRuntime(canonical, false, &err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    session->liveAmobBytes = std::move(canonical);
    session->loaded = true;
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_LoadAmobFile(
    motion_editor_session_t session,
    const char* file_path,
    uint32_t artboard_idx,
    uint32_t state_machine_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::vector<std::uint8_t> bytes;
    if (!ReadFileToBytes(file_path, bytes)) {
        return SetErr(MOTION_EDITOR_ERR_IO, "failed to read .amob file");
    }
    return MotionEditor_LoadAmobBytes(session, bytes.data(), bytes.size(), artboard_idx, state_machine_idx);
}

motion_editor_result_t MotionEditor_ImportRiveBytes(
    motion_editor_session_t session,
    const void* data,
    size_t byte_size,
    uint32_t artboard_idx,
    uint32_t state_machine_idx,
    motion_editor_diag_t* out_diags,
    uint32_t max_diags,
    uint32_t* out_diag_count) {
    if (out_diag_count) *out_diag_count = 0u;
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!data || byte_size < 4u) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "invalid .riv byte buffer");
    }

    MotionDocumentOwner owner;
    const RiveCompileResult res = CompileRiveBytesToMotion(
        static_cast<const std::uint8_t*>(data), byte_size, owner);

    const std::uint32_t totalDiags = static_cast<std::uint32_t>(res.diagnostics.size());
    if (out_diag_count) *out_diag_count = totalDiags;
    if (out_diags && max_diags > 0u) {
        const std::uint32_t copyN = std::min(totalDiags, max_diags);
        for (std::uint32_t i = 0u; i < copyN; ++i) {
            const auto& d = res.diagnostics[i];
            std::memset(&out_diags[i], 0, sizeof(motion_editor_diag_t));
            out_diags[i].severity = static_cast<uint8_t>(d.severity);
            out_diags[i].object_id = d.objectIndex;
            out_diags[i].type_key = d.typeKey;
            CopyStrFixed(out_diags[i].message, d.message);
        }
    }

    if (!res.ok || !owner.Valid()) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, "Rive compile failed");
    }

    std::lock_guard<std::mutex> lock(session->mutex);
    session->artboardIdx = artboard_idx;
    session->stateMachineIdx = state_machine_idx;
    UnpackDocumentViewToBuilder(owner.View(), session->builder);

    std::string err;
    std::vector<std::uint8_t> amobBytes;
    if (!session->builder.BuildAmobBytes(amobBytes, &err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    if (!session->CommitBytesToRuntime(amobBytes, false, &err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    session->liveAmobBytes = std::move(amobBytes);
    session->loaded = true;
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_ImportRiveFile(
    motion_editor_session_t session,
    const char* file_path,
    uint32_t artboard_idx,
    uint32_t state_machine_idx,
    motion_editor_diag_t* out_diags,
    uint32_t max_diags,
    uint32_t* out_diag_count) {
    if (out_diag_count) *out_diag_count = 0u;
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::vector<std::uint8_t> bytes;
    if (!ReadFileToBytes(file_path, bytes)) {
        return SetErr(MOTION_EDITOR_ERR_IO, "failed to read .riv file");
    }
    return MotionEditor_ImportRiveBytes(
        session, bytes.data(), bytes.size(), artboard_idx, state_machine_idx,
        out_diags, max_diags, out_diag_count);
}

motion_editor_result_t MotionEditor_SwapAmobBytes(
    motion_editor_session_t session,
    const void* data,
    size_t byte_size) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!data || byte_size < sizeof(AmobHeader)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "invalid AMOB byte buffer");
    }
    std::lock_guard<std::mutex> lock(session->mutex);
    MotionDocumentOwner tmpOwner;
    std::string err;
    if (!DecodeAmobOwned(data, byte_size, tmpOwner, &err) || !tmpOwner.Valid()) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err.empty() ? "AMOB decode failed" : err);
    }
    UnpackDocumentViewToBuilder(tmpOwner.View(), session->builder);
    std::vector<std::uint8_t> canonical;
    if (!session->builder.BuildAmobBytes(canonical, &err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    if (!session->CommitBytesToRuntime(canonical, true, &err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    session->liveAmobBytes = std::move(canonical);
    session->loaded = true;
    ClearErr();
    return MOTION_EDITOR_OK;
}


motion_editor_result_t MotionEditor_GetActiveScope(motion_editor_session_t session,
    uint32_t* out_artboard_idx, uint32_t* out_state_machine_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (out_artboard_idx) *out_artboard_idx=session->artboardIdx;
    if (out_state_machine_idx) *out_state_machine_idx=session->stateMachineIdx;
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_SelectScope(motion_editor_session_t session,
    uint32_t artboard_idx,uint32_t state_machine_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE,"session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED,"no document loaded");
    if (session->inLiveDrag) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG,"finish the live edit first");
    auto owner=std::make_shared<MotionDocumentOwner>();
    std::string error;
    if (!DecodeAmobOwned(session->liveAmobBytes.data(),session->liveAmobBytes.size(),*owner,&error))
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED,error);
    const auto& doc=owner->View();
    if (artboard_idx>=doc.artboards.size()) return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE,"artboard index out of range");
    const auto& ab=doc.artboards[artboard_idx];
    const auto range=ab.stateMachinesRange;
    const auto within=[&](uint32_t i) { return i>=range.offset && i-range.offset<range.count && i<doc.stateMachines.size(); };
    if (state_machine_idx==kMotionInvalidIndex) {
        state_machine_idx=within(ab.defaultStateMachineIdx) ? ab.defaultStateMachineIdx :
            (range.count!=0u ? range.offset : kMotionInvalidIndex);
    } else if (!within(state_machine_idx)) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE,"state machine is not on the selected artboard");
    }
    auto replacement=session->ownedRuntime.CreateInstance(owner,artboard_idx,state_machine_idx);
    if (!replacement.IsValid()) return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED,"could not initialize selected artboard");
    if (session->ownedHandle.IsValid()) {
        session->ownedRuntime.DestroyInstanceDeferred(session->ownedHandle);
        session->ownedRuntime.FlushDeferredDestroys();
    }
    session->ownedHandle=replacement;
    session->externalRuntime=nullptr;
    session->externalHandle={};
    session->externalWorld=nullptr;
    session->externalNodeId={};
    session->artboardIdx=artboard_idx;
    session->stateMachineIdx=state_machine_idx;
    ++session->patchRevision;
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_ExportAmobBytes(
    motion_editor_session_t session,
    void* out_buf,
    size_t capacity,
    size_t* out_written_size) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!out_written_size) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "out_written_size is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded || session->liveAmobBytes.empty()) {
        *out_written_size = 0u;
        return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    }
    const size_t sz = session->liveAmobBytes.size();
    *out_written_size = sz;
    if (!out_buf) {
        ClearErr();
        return MOTION_EDITOR_OK;
    }
    if (capacity < sz) {
        return SetErr(MOTION_EDITOR_ERR_BUFFER_TOO_SMALL, "output buffer too small");
    }
    std::memcpy(out_buf, session->liveAmobBytes.data(), sz);
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_BeginLiveDrag(motion_editor_session_t session) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    session->inLiveDrag = true;
    session->dragMutated = false;
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_EndLiveDrag(motion_editor_session_t session) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (session->inLiveDrag && session->dragMutated) {
        ++session->patchRevision;
    }
    session->inLiveDrag = false;
    session->dragMutated = false;
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_PatchKeyframe(
    motion_editor_session_t session,
    uint32_t keyframe_global_idx,
    const motion_editor_keyframe_t* kf) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!kf) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "kf is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (keyframe_global_idx >= session->builder.keyFrames.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "keyframe index out of range");
    }

    if (!std::isfinite(kf->time_sec) || !std::isfinite(kf->scalar_value) ||
        !std::isfinite(kf->p0) || !std::isfinite(kf->p1) ||
        !std::isfinite(kf->p2) || !std::isfinite(kf->p3)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite keyframe field");
    }

    MotionKeyFrameDef updated{};
    updated.timeSec = std::max(0.0f, kf->time_sec);
    updated.scalarValue = kf->scalar_value;
    updated.rgbaOrU32 = kf->rgba_or_u32;
    updated.interpKind = static_cast<MotionInterpKind>(kf->interp_kind);
    updated.wpfEaseKind = kf->wpf_ease_kind;
    updated.wpfEaseMode = kf->wpf_ease_mode;
    updated.easeParamMask = kf->ease_param_mask;
    updated.p0 = std::clamp(kf->p0, 0.0f, 1.0f);
    updated.p1 = std::clamp(kf->p1, -2.0f, 3.0f);
    updated.p2 = std::clamp(kf->p2, 0.0f, 1.0f);
    updated.p3 = std::clamp(kf->p3, -2.0f, 3.0f);

    // Check whether time ordering within owning track remained monotonic (enables O(1) CoW in-place patch!)
    bool orderChanged = false;
    for (const MotionTrackDef& tr : session->builder.tracks) {
        const std::uint32_t start = tr.keyFramesRange.offset;
        const std::uint32_t end = start + tr.keyFramesRange.count;
        if (keyframe_global_idx >= start && keyframe_global_idx < end) {
            if (keyframe_global_idx > start && updated.timeSec < session->builder.keyFrames[keyframe_global_idx - 1u].timeSec) {
                orderChanged = true;
            }
            if (keyframe_global_idx + 1u < end && updated.timeSec > session->builder.keyFrames[keyframe_global_idx + 1u].timeSec) {
                orderChanged = true;
            }
            session->builder.keyFrames[keyframe_global_idx] = updated;
            if (orderChanged) {
                std::stable_sort(
                    session->builder.keyFrames.begin() + start,
                    session->builder.keyFrames.begin() + end,
                    [](const MotionKeyFrameDef& a, const MotionKeyFrameDef& b) {
                        return a.timeSec < b.timeSec;
                    });
            }
            break;
        }
    }

    std::string err;
    if (!orderChanged &&
        PatchSectionElementInPlace(session->liveAmobBytes, kSecTagKFRM, keyframe_global_idx, updated)) {
        if (!session->CommitBytesToRuntime(session->liveAmobBytes, true, &err)) {
            return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
        }
        ClearErr();
        return MOTION_EDITOR_OK;
    }

    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_PatchTrackSpring(
    motion_editor_session_t session,
    uint32_t track_global_idx,
    float stiffness,
    float damping,
    float mass) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (track_global_idx >= session->builder.tracks.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "track index out of range");
    }

    if (!std::isfinite(stiffness) || !std::isfinite(damping) || !std::isfinite(mass)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite spring parameter");
    }

    MotionTrackDef& tr = session->builder.tracks[track_global_idx];
    tr.springStiffness = std::clamp(stiffness, 0.01f, 100000.0f);
    tr.springDamping = std::clamp(damping, 0.01f, 100000.0f);
    tr.springMass = std::clamp(mass, 0.01f, 100000.0f);

    std::string err;
    if (PatchSectionElementInPlace(session->liveAmobBytes, kSecTagTRK, track_global_idx, tr)) {
        if (!session->CommitBytesToRuntime(session->liveAmobBytes, true, &err)) {
            return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
        }
        ClearErr();
        return MOTION_EDITOR_OK;
    }
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

#include "MotionVectorPointPatch.inl"
#include "MotionVectorTopology.inl"

motion_editor_result_t MotionEditor_PatchNodeRestTransform(
    motion_editor_session_t session,
    uint32_t node_local_idx,
    float x,
    float y,
    float rotation_rad,
    float scale_x,
    float scale_y,
    float opacity,
    bool hidden) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded || session->artboardIdx >= session->builder.artboards.size()) {
        return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    }
    const auto& ab = session->builder.artboards[session->artboardIdx];
    if (node_local_idx >= ab.nodesRange.count) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "node index out of range");
    }
    const std::uint32_t globalIdx = ab.nodesRange.offset + node_local_idx;
    if (globalIdx >= session->builder.nodes.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "global node index out of range");
    }

    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(rotation_rad) ||
        !std::isfinite(scale_x) || !std::isfinite(scale_y) || !std::isfinite(opacity)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite node transform field");
    }

    MotionNodeDef& nd = session->builder.nodes[globalIdx];
    nd.x = x;
    nd.y = y;
    nd.rotationRad = rotation_rad;
    nd.scaleX = scale_x;
    nd.scaleY = scale_y;
    nd.opacity = std::clamp(opacity, 0.0f, 1.0f);
    nd.hidden = hidden ? 1u : 0u;

    std::string err;
    if (PatchSectionElementInPlace(session->liveAmobBytes, kSecTagNODE, globalIdx, nd)) {
        if (!session->CommitBytesToRuntime(session->liveAmobBytes, true, &err)) {
            return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
        }
        ClearErr();
        return MOTION_EDITOR_OK;
    }
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_PatchTransition(
    motion_editor_session_t session,
    uint32_t transition_global_idx,
    const motion_editor_transition_patch_t* patch) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!patch) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "patch is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (transition_global_idx >= session->builder.smTransitions.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "transition index out of range");
    }

    if (!std::isfinite(patch->duration_sec) || !std::isfinite(patch->exit_time)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite transition field");
    }

    MotionSmTransitionDef& tr = session->builder.smTransitions[transition_global_idx];
    tr.durationSec = std::max(0.0f, patch->duration_sec);
    tr.exitTime = std::max(0.0f, patch->exit_time);
    tr.flags = patch->flags;
    tr.easeKind = static_cast<MotionInterpKind>(patch->ease_kind);
    tr.wpfEaseKind = patch->wpf_ease_kind;
    tr.wpfEaseMode = patch->wpf_ease_mode;

    std::string err;
    if (PatchSectionElementInPlace(session->liveAmobBytes, kSecTagSMTR, transition_global_idx, tr)) {
        if (!session->CommitBytesToRuntime(session->liveAmobBytes, true, &err)) {
            return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
        }
        ClearErr();
        return MOTION_EDITOR_OK;
    }
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_PatchCollider(
    motion_editor_session_t session,
    uint32_t collider_idx,
    const motion_editor_collider_t* col) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!col) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "col is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (collider_idx >= session->builder.colliders.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "collider index out of range");
    }

    if (!std::isfinite(col->offset_x) || !std::isfinite(col->offset_y) ||
        !std::isfinite(col->half_w) || !std::isfinite(col->half_h) || !std::isfinite(col->rotation_rad)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite collider field");
    }

    MotionColliderDef& c = session->builder.colliders[collider_idx];
    bool renamed = false;
    if (col->name[0] != '\0') {
        const std::string_view newName(col->name);
        if (HashMotionName64(newName) != c.name.nameHash64) {
            c.name = session->builder.InternString(newName);
            renamed = true;
        }
    }
    c.boneNodeIdx = col->bone_node_index;
    c.shape = static_cast<MotionColliderShape>(col->shape);
    c.role = col->role;
    c.layerMask = col->layer_mask;
    c.offsetX = col->offset_x;
    c.offsetY = col->offset_y;
    c.halfW = std::max(0.5f, col->half_w);
    c.halfH = std::max(0.5f, col->half_h);
    c.rotationRad = col->rotation_rad;

    std::string err;
    if (!renamed && PatchSectionElementInPlace(session->liveAmobBytes, kSecTagCLDR, collider_idx, c)) {
        if (!session->CommitBytesToRuntime(session->liveAmobBytes, true, &err)) {
            return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
        }
        ClearErr();
        return MOTION_EDITOR_OK;
    }
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_AddKeyframe(
    motion_editor_session_t session,
    uint32_t track_global_idx,
    const motion_editor_keyframe_t* kf,
    uint32_t* out_keyframe_global_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!kf) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "kf is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (track_global_idx >= session->builder.tracks.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "track index out of range");
    }
    if (!std::isfinite(kf->time_sec) || !std::isfinite(kf->scalar_value) ||
        !std::isfinite(kf->p0) || !std::isfinite(kf->p1) ||
        !std::isfinite(kf->p2) || !std::isfinite(kf->p3)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite keyframe field");
    }

    MotionKeyFrameDef def{};
    def.timeSec = std::max(0.0f, kf->time_sec);
    def.scalarValue = kf->scalar_value;
    def.rgbaOrU32 = kf->rgba_or_u32;
    def.interpKind = static_cast<MotionInterpKind>(kf->interp_kind);
    def.wpfEaseKind = kf->wpf_ease_kind;
    def.wpfEaseMode = kf->wpf_ease_mode;
    def.easeParamMask = kf->ease_param_mask;
    def.p0 = kf->p0;
    def.p1 = kf->p1;
    def.p2 = kf->p2;
    def.p3 = kf->p3;

    const std::uint32_t start = session->builder.tracks[track_global_idx].keyFramesRange.offset;
    const std::uint32_t count = session->builder.tracks[track_global_idx].keyFramesRange.count;
    std::uint32_t insertPos = start;
    while (insertPos < start + count &&
           session->builder.keyFrames[insertPos].timeSec <= def.timeSec) {
        ++insertPos;
    }

    session->builder.keyFrames.insert(
        session->builder.keyFrames.begin() + static_cast<std::ptrdiff_t>(insertPos), def);
    session->builder.tracks[track_global_idx].keyFramesRange.count += 1u;

    for (std::uint32_t ti = 0u; ti < session->builder.tracks.size(); ++ti) {
        if (ti == track_global_idx) continue;
        if (session->builder.tracks[ti].keyFramesRange.offset >= insertPos ||
            (session->builder.tracks[ti].keyFramesRange.offset == start && ti > track_global_idx)) {
            session->builder.tracks[ti].keyFramesRange.offset += 1u;
        }
    }

    // Expand owning clip duration if new keyframe extends beyond clip end
    for (MotionClipDef& clip : session->builder.clips) {
        if (track_global_idx >= clip.tracksRange.offset &&
            track_global_idx < clip.tracksRange.offset + clip.tracksRange.count) {
            if (def.timeSec > clip.durationSec) {
                clip.durationSec = def.timeSec;
            }
        }
    }

    if (out_keyframe_global_idx) *out_keyframe_global_idx = insertPos;

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_RemoveKeyframe(
    motion_editor_session_t session,
    uint32_t track_global_idx,
    uint32_t keyframe_local_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (track_global_idx >= session->builder.tracks.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "track index out of range");
    }
    auto& tr = session->builder.tracks[track_global_idx];
    if (keyframe_local_idx >= tr.keyFramesRange.count) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "keyframe local index out of range");
    }

    const std::uint32_t removePos = tr.keyFramesRange.offset + keyframe_local_idx;
    session->builder.keyFrames.erase(
        session->builder.keyFrames.begin() + static_cast<std::ptrdiff_t>(removePos));
    tr.keyFramesRange.count -= 1u;

    for (std::uint32_t ti = 0u; ti < session->builder.tracks.size(); ++ti) {
        if (ti == track_global_idx) continue;
        if (session->builder.tracks[ti].keyFramesRange.offset > removePos) {
            session->builder.tracks[ti].keyFramesRange.offset -= 1u;
        }
    }

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_AddEventKey(
    motion_editor_session_t session,
    uint32_t clip_idx,
    const motion_editor_event_key_t* ev,
    uint32_t* out_event_global_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!ev) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "ev is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    clip_idx=session->ClipGlobal(clip_idx);
    if (clip_idx >= session->builder.clips.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "clip index out of range");
    }
    if (!std::isfinite(ev->time_sec) || !std::isfinite(ev->float_arg)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite event key field");
    }

    MotionEventKeyDef def{};
    def.timeSec = std::max(0.0f, ev->time_sec);
    def.eventId = ev->event_id;
    def.intArg = ev->int_arg;
    def.floatArg = ev->float_arg;
    def.name = session->builder.InternString(ev->name);
    def.stringArg = session->builder.InternString(ev->string_arg);

    MotionClipDef& clip = session->builder.clips[clip_idx];
    if (clip.eventsRange.count == 0u) {
        clip.eventsRange.offset = static_cast<std::uint32_t>(session->builder.eventKeys.size());
    }
    const std::uint32_t start = clip.eventsRange.offset;
    const std::uint32_t count = clip.eventsRange.count;
    std::uint32_t insertPos = start;
    while (insertPos < start + count &&
           session->builder.eventKeys[insertPos].timeSec <= def.timeSec) {
        ++insertPos;
    }

    session->builder.eventKeys.insert(
        session->builder.eventKeys.begin() + static_cast<std::ptrdiff_t>(insertPos), def);
    clip.eventsRange.count += 1u;

    for (std::uint32_t ci = 0u; ci < session->builder.clips.size(); ++ci) {
        if (ci == clip_idx || session->builder.clips[ci].eventsRange.count == 0u) continue;
        if (session->builder.clips[ci].eventsRange.offset >= insertPos) {
            session->builder.clips[ci].eventsRange.offset += 1u;
        }
    }

    if (out_event_global_idx) *out_event_global_idx = insertPos;

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_RemoveEventKey(
    motion_editor_session_t session,
    uint32_t clip_idx,
    uint32_t event_local_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    clip_idx=session->ClipGlobal(clip_idx);
    if (clip_idx >= session->builder.clips.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "clip index out of range");
    }
    MotionClipDef& clip = session->builder.clips[clip_idx];
    if (event_local_idx >= clip.eventsRange.count) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "event local index out of range");
    }

    const std::uint32_t removePos = clip.eventsRange.offset + event_local_idx;
    session->builder.eventKeys.erase(
        session->builder.eventKeys.begin() + static_cast<std::ptrdiff_t>(removePos));
    clip.eventsRange.count -= 1u;

    for (std::uint32_t ci = 0u; ci < session->builder.clips.size(); ++ci) {
        if (ci == clip_idx || session->builder.clips[ci].eventsRange.count == 0u) continue;
        if (session->builder.clips[ci].eventsRange.offset > removePos) {
            session->builder.clips[ci].eventsRange.offset -= 1u;
        }
    }

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_AddCollider(
    motion_editor_session_t session,
    const motion_editor_collider_t* col,
    uint32_t* out_collider_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!col) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "col is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (!std::isfinite(col->offset_x) || !std::isfinite(col->offset_y) ||
        !std::isfinite(col->half_w) || !std::isfinite(col->half_h) || !std::isfinite(col->rotation_rad)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite collider field");
    }

    MotionColliderDef def{};
    def.name = session->builder.InternString(col->name);
    def.boneNodeIdx = col->bone_node_index;
    def.shape = static_cast<MotionColliderShape>(col->shape);
    def.role = col->role;
    def.layerMask = col->layer_mask;
    def.offsetX = col->offset_x;
    def.offsetY = col->offset_y;
    def.halfW = std::max(0.5f, col->half_w);
    def.halfH = std::max(0.5f, col->half_h);
    def.rotationRad = col->rotation_rad;

    const std::uint32_t idx = static_cast<std::uint32_t>(session->builder.colliders.size());
    session->builder.colliders.push_back(def);
    if (out_collider_idx) *out_collider_idx = idx;

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_RemoveCollider(
    motion_editor_session_t session,
    uint32_t collider_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (collider_idx >= session->builder.colliders.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "collider index out of range");
    }
    session->builder.colliders.erase(
        session->builder.colliders.begin() + static_cast<std::ptrdiff_t>(collider_idx));

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_AddTransition(
    motion_editor_session_t session,
    uint32_t layer_idx,
    uint32_t from_state_idx,
    uint32_t to_state_idx,
    float duration_sec,
    uint32_t* out_transition_global_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    layer_idx=session->LayerGlobal(layer_idx);
    if (layer_idx >= session->builder.smLayers.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "layer index out of range");
    }
    const auto& layer = session->builder.smLayers[layer_idx];
    if (from_state_idx >= layer.statesRange.count || to_state_idx >= layer.statesRange.count) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "state index out of range");
    }
    const std::uint32_t globalFrom = layer.statesRange.offset + from_state_idx;
    if (globalFrom >= session->builder.smStates.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "global state index out of range");
    }
    if (!std::isfinite(duration_sec)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite transition duration");
    }

    auto& fromState = session->builder.smStates[globalFrom];
    const std::uint32_t insertPos = (fromState.transitionsRange.count > 0u)
        ? (fromState.transitionsRange.offset + fromState.transitionsRange.count)
        : static_cast<std::uint32_t>(session->builder.smTransitions.size());
    if (fromState.transitionsRange.count == 0u) {
        fromState.transitionsRange.offset = insertPos;
    }

    MotionSmTransitionDef tr{};
    tr.toStateIdx = to_state_idx;
    tr.durationSec = std::max(0.0f, duration_sec);
    tr.exitTime = 1.0f;
    tr.flags = 4u; // Bit 2 = interruptible
    tr.conditionsRange = {0u, 0u};

    session->builder.smTransitions.insert(
        session->builder.smTransitions.begin() + static_cast<std::ptrdiff_t>(insertPos),
        tr);
    fromState.transitionsRange.count += 1u;

    for (std::uint32_t si = 0u; si < session->builder.smStates.size(); ++si) {
        if (si == globalFrom) continue;
        if (session->builder.smStates[si].transitionsRange.count > 0u &&
            session->builder.smStates[si].transitionsRange.offset >= insertPos) {
            session->builder.smStates[si].transitionsRange.offset += 1u;
        }
    }

    if (out_transition_global_idx) *out_transition_global_idx = insertPos;

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_RemoveTransition(
    motion_editor_session_t session,
    uint32_t transition_global_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (transition_global_idx >= session->builder.smTransitions.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "transition index out of range");
    }

    std::uint32_t ownerState = kMotionInvalidIndex;
    for (std::uint32_t si = 0u; si < session->builder.smStates.size(); ++si) {
        const auto& r = session->builder.smStates[si].transitionsRange;
        if (r.count > 0u && transition_global_idx >= r.offset && transition_global_idx < r.offset + r.count) {
            ownerState = si;
            break;
        }
    }
    if (ownerState == kMotionInvalidIndex) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "owning state for transition not found");
    }

    session->builder.smTransitions.erase(
        session->builder.smTransitions.begin() + static_cast<std::ptrdiff_t>(transition_global_idx));
    session->builder.smStates[ownerState].transitionsRange.count -= 1u;

    for (std::uint32_t si = 0u; si < session->builder.smStates.size(); ++si) {
        if (si == ownerState) continue;
        if (session->builder.smStates[si].transitionsRange.count > 0u &&
            session->builder.smStates[si].transitionsRange.offset > transition_global_idx) {
            session->builder.smStates[si].transitionsRange.offset -= 1u;
        }
    }

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_AddInput(
    motion_editor_session_t session,
    const char* name,
    uint8_t kind,
    float default_value,
    uint32_t* out_input_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!name || name[0] == '\0') return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "input name is empty");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (session->stateMachineIdx>=session->builder.stateMachines.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "document has no state machine");
    }
    if (!std::isfinite(default_value)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite input default value");
    }

    auto& sm = session->builder.stateMachines[session->stateMachineIdx];
    const std::uint32_t insertPos = (sm.inputsRange.count > 0u)
        ? (sm.inputsRange.offset + sm.inputsRange.count)
        : static_cast<std::uint32_t>(session->builder.smInputs.size());
    if (sm.inputsRange.count == 0u) {
        sm.inputsRange.offset = insertPos;
    }

    MotionSmInputDef def{};
    def.name = session->builder.InternString(name);
    def.kind = (kind == 1u) ? MotionSmInputKind::Bool
             : (kind == 2u) ? MotionSmInputKind::Trigger
                            : MotionSmInputKind::Number;
    def.defaultValue = default_value;

    session->builder.smInputs.insert(
        session->builder.smInputs.begin() + static_cast<std::ptrdiff_t>(insertPos),
        def);
    sm.inputsRange.count += 1u;

    for (std::size_t si=0u;si<session->builder.stateMachines.size();++si) {
        if (si==session->stateMachineIdx) continue;
        if (session->builder.stateMachines[si].inputsRange.count > 0u &&
            session->builder.stateMachines[si].inputsRange.offset >= insertPos) {
            session->builder.stateMachines[si].inputsRange.offset += 1u;
        }
    }

    const std::uint32_t localIdx = insertPos - sm.inputsRange.offset;
    if (out_input_idx) *out_input_idx = localIdx;

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_RemoveInput(
    motion_editor_session_t session,
    uint32_t input_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (session->stateMachineIdx>=session->builder.stateMachines.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "document has no state machine");
    }

    auto& sm = session->builder.stateMachines[session->stateMachineIdx];
    if (input_idx >= sm.inputsRange.count) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "input index out of range");
    }
    const std::uint32_t removePos = sm.inputsRange.offset + input_idx;
    session->builder.smInputs.erase(
        session->builder.smInputs.begin() + static_cast<std::ptrdiff_t>(removePos));
    sm.inputsRange.count -= 1u;

    for (std::size_t si=0u;si<session->builder.stateMachines.size();++si) {
        if (si==session->stateMachineIdx) continue;
        if (session->builder.stateMachines[si].inputsRange.count > 0u &&
            session->builder.stateMachines[si].inputsRange.offset > removePos) {
            session->builder.stateMachines[si].inputsRange.offset -= 1u;
        }
    }
    // Listener inputs are state-machine-local. AlignTarget stores a node index instead.
    auto& listeners=session->builder.listeners;
    listeners.erase(std::remove_if(listeners.begin(),listeners.end(),[&](MotionListenerDef& listener) {
        if (listener.stateMachineIdx!=session->stateMachineIdx || listener.actionType>2u || listener.inputIdx==kMotionInvalidIndex) return false;
        if (listener.inputIdx==input_idx) return true;
        if (listener.inputIdx>input_idx) --listener.inputIdx;
        return false;
    }),listeners.end());
    // Binding inputs are also local to the target state machine.
    auto& bindings = session->builder.bindings;
    bindings.erase(std::remove_if(bindings.begin(), bindings.end(), [&](MotionBindingDef& binding) {
        if (binding.targetDomain != 1u || binding.targetNodeOrSmIdx != session->stateMachineIdx) return false;
        if (binding.targetPropOrInput == input_idx) return true;
        if (binding.targetPropOrInput > input_idx) --binding.targetPropOrInput;
        return false;
    }), bindings.end());
    // Only conditions owned by this state machine reference its local input table.
    auto& b=session->builder;
    for (uint32_t l=0u;l<sm.layersRange.count;++l) {
        const auto states=b.smLayers[sm.layersRange.offset+l].statesRange;
        for (uint32_t i=0u;i<states.count;++i) {
            const auto transitions=b.smStates[states.offset+i].transitionsRange;
            for (uint32_t j=0u;j<transitions.count;++j) {
                const auto conditions=b.smTransitions[transitions.offset+j].conditionsRange;
                for (uint32_t k=0u;k<conditions.count;++k) {
                    auto& cond=b.smConditions[conditions.offset+k];
                    if (cond.inputIdx==input_idx) cond.inputIdx=kMotionInvalidIndex;
                    else if (cond.inputIdx!=kMotionInvalidIndex && cond.inputIdx>input_idx) --cond.inputIdx;
                }
            }
        }
    }

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_AddTransitionCondition(
    motion_editor_session_t session,
    uint32_t transition_global_idx,
    uint32_t input_idx,
    uint8_t op,
    float threshold,
    uint32_t* out_cond_global_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (transition_global_idx >= session->builder.smTransitions.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "transition index out of range");
    }
    if (input_idx >= session->builder.smInputs.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "input index out of range");
    }
    if (!std::isfinite(threshold)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite condition threshold");
    }

    auto& tr = session->builder.smTransitions[transition_global_idx];
    const std::uint32_t insertPos = (tr.conditionsRange.count > 0u)
        ? (tr.conditionsRange.offset + tr.conditionsRange.count)
        : static_cast<std::uint32_t>(session->builder.smConditions.size());
    if (tr.conditionsRange.count == 0u) {
        tr.conditionsRange.offset = insertPos;
    }

    MotionSmConditionDef cond{};
    cond.inputIdx = input_idx;
    cond.op = static_cast<MotionSmCondOp>(std::min<uint8_t>(op, 6u));
    cond.threshold = threshold;

    session->builder.smConditions.insert(
        session->builder.smConditions.begin() + static_cast<std::ptrdiff_t>(insertPos),
        cond);
    tr.conditionsRange.count += 1u;

    for (std::uint32_t ti = 0u; ti < session->builder.smTransitions.size(); ++ti) {
        if (ti == transition_global_idx) continue;
        if (session->builder.smTransitions[ti].conditionsRange.count > 0u &&
            session->builder.smTransitions[ti].conditionsRange.offset >= insertPos) {
            session->builder.smTransitions[ti].conditionsRange.offset += 1u;
        }
    }

    if (out_cond_global_idx) *out_cond_global_idx = insertPos;

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_RemoveTransitionCondition(
    motion_editor_session_t session,
    uint32_t transition_global_idx,
    uint32_t cond_local_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (transition_global_idx >= session->builder.smTransitions.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "transition index out of range");
    }
    auto& tr = session->builder.smTransitions[transition_global_idx];
    if (cond_local_idx >= tr.conditionsRange.count) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "condition local index out of range");
    }

    const std::uint32_t removePos = tr.conditionsRange.offset + cond_local_idx;
    session->builder.smConditions.erase(
        session->builder.smConditions.begin() + static_cast<std::ptrdiff_t>(removePos));
    tr.conditionsRange.count -= 1u;

    for (std::uint32_t ti = 0u; ti < session->builder.smTransitions.size(); ++ti) {
        if (ti == transition_global_idx) continue;
        if (session->builder.smTransitions[ti].conditionsRange.count > 0u &&
            session->builder.smTransitions[ti].conditionsRange.offset > removePos) {
            session->builder.smTransitions[ti].conditionsRange.offset -= 1u;
        }
    }

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_PatchTransitionCondition(
    motion_editor_session_t session,
    uint32_t cond_global_idx,
    uint32_t input_idx,
    uint8_t op,
    float threshold) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (cond_global_idx >= session->builder.smConditions.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "condition index out of range");
    }
    if (input_idx >= session->builder.smInputs.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "input index out of range");
    }
    if (!std::isfinite(threshold)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite condition threshold");
    }

    MotionSmConditionDef& cond = session->builder.smConditions[cond_global_idx];
    cond.inputIdx = input_idx;
    cond.op = static_cast<MotionSmCondOp>(std::min<uint8_t>(op, 6u));
    cond.threshold = threshold;

    std::string err;
    if (PatchSectionElementInPlace(session->liveAmobBytes, kSecTagSMCD, cond_global_idx, cond)) {
        if (!session->CommitBytesToRuntime(session->liveAmobBytes, true, &err)) {
            return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
        }
        ClearErr();
        return MOTION_EDITOR_OK;
    }
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

namespace {

void ShiftAllNodeIndicesFrom(MotionDocumentBuilder& b, std::uint32_t fromGlobal, std::int32_t delta) {
    auto shiftIdx = [fromGlobal, delta](std::uint32_t& idx) {
        if (idx != kMotionInvalidIndex && idx >= fromGlobal) {
            idx = static_cast<std::uint32_t>(static_cast<std::int64_t>(idx) + delta);
        }
    };
    for (auto& nd : b.nodes) shiftIdx(nd.parentNodeIdx);
    for (auto& u : b.u32Indices) shiftIdx(u);
    for (auto& tr : b.tracks) shiftIdx(tr.targetNodeIdx);
    for (auto& cl : b.colliders) shiftIdx(cl.boneNodeIdx);
    for (auto& cn : b.constraints) {
        shiftIdx(cn.ownerNodeIdx);
        shiftIdx(cn.targetNodeIdx);
        shiftIdx(cn.auxNodeIdx);
    }
    for (auto& ph : b.physics) shiftIdx(ph.targetNodeIdx);
    for (auto& ls : b.listeners) {
        shiftIdx(ls.targetNodeIdx);
        if (ls.actionType==3u) shiftIdx(ls.inputIdx); // AlignTarget references a node.
    }
    for (auto& sl : b.slots) shiftIdx(sl.anchorNodeIdx);
    for (auto& ms : b.meshes) shiftIdx(ms.ownerNodeIdx);
    for (auto& tx : b.texts) shiftIdx(tx.ownerNodeIdx);
    for(auto& tp:b.textPaths){shiftIdx(tp.ownerNodeIdx);shiftIdx(tp.pathNodeIdx);}
    for (auto& sb : b.skinBones) shiftIdx(sb.boneNodeIdx);
    for (auto& cr : b.clipRefs) shiftIdx(cr.sourceNodeIdx);
    for (auto& bd : b.bindings) {
        if (bd.targetDomain == 0u) shiftIdx(bd.targetNodeOrSmIdx);
    }
}

// Insert at the active artboard's end, preserving existing local indices and
// relocating the global references of following artboards.
std::uint32_t InsertArtboardNode(MotionDocumentBuilder& builder, std::uint32_t artboardIdx, MotionNodeDef node) {
    auto& artboard = builder.artboards[artboardIdx];
    const std::uint32_t at = artboard.nodesRange.offset + artboard.nodesRange.count;
    if (at < builder.nodes.size()) {
        ShiftAllNodeIndicesFrom(builder, at, 1);
        for (std::size_t ai = 0; ai < builder.artboards.size(); ++ai) {
            if (ai != artboardIdx && builder.artboards[ai].nodesRange.offset >= at) {
                ++builder.artboards[ai].nodesRange.offset;
            }
        }
    }
    builder.nodes.insert(builder.nodes.begin() + static_cast<std::ptrdiff_t>(at), node);
    ++artboard.nodesRange.count;
    return at;
}

void AppendU32IndexToRange(MotionDocumentBuilder& b, Range32& targetRange, std::uint32_t val) {
    if (targetRange.count == 0u) {
        targetRange.offset = static_cast<std::uint32_t>(b.u32Indices.size());
    }
    const std::uint32_t insertPos = targetRange.offset + targetRange.count;
    b.u32Indices.insert(b.u32Indices.begin() + static_cast<std::ptrdiff_t>(insertPos), val);
    targetRange.count += 1u;
    for (auto& nd : b.nodes) {
        if (&nd.childrenRange != &targetRange &&
            nd.childrenRange.count > 0u &&
            nd.childrenRange.offset >= insertPos) {
            nd.childrenRange.offset += 1u;
        }
    }
    for (auto& ab : b.artboards) {
        if (&ab.renderOrderRange != &targetRange &&
            ab.renderOrderRange.count > 0u &&
            ab.renderOrderRange.offset >= insertPos) {
            ab.renderOrderRange.offset += 1u;
        }
    }
}

} // namespace

#include "MotionPenCAPI.inl"
#include "MotionTextCAPI.inl"
#include "MotionNestedArtboardCAPI.inl"

motion_editor_result_t MotionEditor_AddNode(
    motion_editor_session_t session,
    uint32_t parent_local_idx,
    uint8_t kind,
    const char* name,
    float x,
    float y,
    float bone_length,
    uint32_t* out_node_local_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded || session->artboardIdx >= session->builder.artboards.size()) {
        return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    }

    auto& b = session->builder;
    const auto& abRead = b.artboards[session->artboardIdx];
    const std::uint32_t abOff = abRead.nodesRange.offset;
    const std::uint32_t abCount = abRead.nodesRange.count;
    const std::uint32_t parentGlobal = (parent_local_idx < abCount)
        ? (abOff + parent_local_idx)
        : (abCount > 0u ? abOff : kMotionInvalidIndex);

    const std::uint8_t clampedKind = std::min<std::uint8_t>(kind, 8u);
    std::string_view fallbackName = "Group";
    if (clampedKind == 1u) fallbackName = "Bone";
    else if (clampedKind == 2u) fallbackName = "Shape";
    else if (clampedKind == 3u) fallbackName = "ImageMesh";
    else if (clampedKind == 4u) fallbackName = "Slot";
    else if (clampedKind == 5u) fallbackName = "Hitbox";
    else if (clampedKind == 6u) fallbackName = "Socket";
    else if (clampedKind == 7u) fallbackName = "NestedArtboard";
    else if (clampedKind == 8u) fallbackName = "UiTargetRef";

    MotionNodeDef nd{};
    nd.name = b.InternString((name && name[0] != '\0') ? std::string_view(name) : fallbackName);
    nd.kind = static_cast<MotionNodeKind>(clampedKind);
    nd.parentNodeIdx = parentGlobal;
    nd.x = std::isfinite(x) ? x : 0.0f;
    nd.y = std::isfinite(y) ? y : 0.0f;
    nd.scaleX = 1.0f;
    nd.scaleY = 1.0f;
    nd.opacity = 1.0f;
    nd.boneLength = (clampedKind == 1u)
        ? std::max(1.0f, std::isfinite(bone_length) ? bone_length : 36.0f)
        : 0.0f;

    const std::uint32_t insertGlobal = InsertArtboardNode(b, session->artboardIdx, nd);

    if (parentGlobal != kMotionInvalidIndex && parentGlobal < b.nodes.size()) {
        AppendU32IndexToRange(b, b.nodes[parentGlobal].childrenRange, insertGlobal);
    }
    if (clampedKind == static_cast<std::uint8_t>(MotionNodeKind::Shape)) {
        AppendU32IndexToRange(b, b.artboards[session->artboardIdx].renderOrderRange, insertGlobal);
    }

    if (out_node_local_idx) {
        *out_node_local_idx = abCount;
    }

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_AddIkConstraint(
    motion_editor_session_t session,
    uint32_t upper_node_local_idx,
    uint32_t lower_node_local_idx,
    uint32_t target_node_local_idx,
    float strength,
    uint32_t* out_constraint_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded || session->artboardIdx >= session->builder.artboards.size()) {
        return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    }

    auto& b = session->builder;
    const auto& ab = b.artboards[session->artboardIdx];
    const std::uint32_t abOff = ab.nodesRange.offset;
    const std::uint32_t abCount = ab.nodesRange.count;
    if (upper_node_local_idx >= abCount ||
        lower_node_local_idx >= abCount ||
        target_node_local_idx >= abCount) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "IK node index out of range");
    }
    if (upper_node_local_idx == lower_node_local_idx ||
        target_node_local_idx == upper_node_local_idx ||
        target_node_local_idx == lower_node_local_idx) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "IK nodes must be distinct");
    }

    MotionConstraintDef c{};
    c.kind = MotionConstraintKind::IkTwoBone;
    c.ownerNodeIdx = abOff + upper_node_local_idx;
    c.auxNodeIdx = abOff + lower_node_local_idx;
    c.targetNodeIdx = abOff + target_node_local_idx;
    c.strength = std::isfinite(strength) ? std::clamp(strength, 0.0f, 1.0f) : 1.0f;

    const std::uint32_t idx = static_cast<std::uint32_t>(b.constraints.size());
    b.constraints.push_back(c);
    if (out_constraint_idx) *out_constraint_idx = idx;

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_RemoveNode(
    motion_editor_session_t session,
    uint32_t node_local_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded || session->artboardIdx >= session->builder.artboards.size()) {
        return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    }

    auto& b = session->builder;
    const auto& ab = b.artboards[session->artboardIdx];
    const std::uint32_t abOff = ab.nodesRange.offset;
    const std::uint32_t abCount = ab.nodesRange.count;
    if (node_local_idx == 0u || node_local_idx >= abCount) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "cannot delete root or out-of-range node");
    }

    const std::uint32_t totalNodes = static_cast<std::uint32_t>(b.nodes.size());
    std::vector<std::uint8_t> removeMask(totalNodes, 0u);
    const std::uint32_t rootGlobal = abOff + node_local_idx;
    if (rootGlobal >= totalNodes) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "global node index out of range");
    }
    removeMask[rootGlobal] = 1u;

    bool added = true;
    while (added) {
        added = false;
        for (std::uint32_t i = abOff; i < abOff + abCount && i < totalNodes; ++i) {
            if (removeMask[i] != 0u) continue;
            const std::uint32_t p = b.nodes[i].parentNodeIdx;
            if (p < totalNodes && removeMask[p] != 0u) {
                removeMask[i] = 1u;
                added = true;
            }
        }
    }

    // Packed vertex indices refer to slots within these palettes, not node IDs.
    // Do not delete a bone still used by a surviving shape/mesh; its binding
    // must be removed first so the operation never silently distorts artwork.
    const auto skinWouldLoseBone = [&](Range32 palette) {
        for (std::uint32_t i = 0; i < palette.count && palette.offset + i < b.skinBones.size(); ++i) {
            const auto index = b.skinBones[palette.offset + i].boneNodeIdx;
            if (index < totalNodes && removeMask[index] != 0u) return true;
        }
        return false;
    };
    for (std::uint32_t i = 0; i < totalNodes; ++i) {
        if (removeMask[i] != 0u) continue;
        const auto range = b.nodes[i].pathsRange;
        for (std::uint32_t j = 0u; j < range.count && range.offset + j < b.paths.size(); ++j) {
            if (skinWouldLoseBone(b.paths[range.offset + j].skinBonesRange))
                return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "Unbind the vector from its bones before deleting a bone it uses.");
        }
    }
    for (const auto& mesh : b.meshes) {
        if (mesh.ownerNodeIdx < totalNodes && removeMask[mesh.ownerNodeIdx] == 0u && skinWouldLoseBone(mesh.skinBonesRange))
            return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "A surviving image mesh still uses this bone.");
    }

    std::vector<std::uint32_t> oldToNew(totalNodes, kMotionInvalidIndex);
    std::vector<MotionNodeDef> newNodes;
    newNodes.reserve(totalNodes);
    std::uint32_t deletedInAb = 0u;
    for (std::uint32_t i = 0u; i < totalNodes; ++i) {
        if (removeMask[i] != 0u) {
            if (i >= abOff && i < abOff + abCount) ++deletedInAb;
            continue;
        }
        oldToNew[i] = static_cast<std::uint32_t>(newNodes.size());
        newNodes.push_back(b.nodes[i]);
    }

    for (auto& nd : newNodes) {
        if (nd.parentNodeIdx != kMotionInvalidIndex) {
            nd.parentNodeIdx = (nd.parentNodeIdx < oldToNew.size()) ? oldToNew[nd.parentNodeIdx] : kMotionInvalidIndex;
        }
    }
    b.nodes = std::move(newNodes);
    b.artboards[session->artboardIdx].nodesRange.count -= deletedInAb;
    for (std::size_t ai = 0u; ai < b.artboards.size(); ++ai) {
        if (ai != session->artboardIdx && b.artboards[ai].nodesRange.offset > abOff) {
            b.artboards[ai].nodesRange.offset -= deletedInAb;
        }
    }

    std::vector<std::uint32_t> oldPool = std::move(b.u32Indices);
    b.u32Indices.clear();
    auto remapRange = [&](Range32& r) {
        const std::uint32_t newOff = static_cast<std::uint32_t>(b.u32Indices.size());
        std::uint32_t newCnt = 0u;
        for (std::uint32_t k = 0u; k < r.count; ++k) {
            const std::uint32_t idx = r.offset + k;
            if (idx < oldPool.size()) {
                const std::uint32_t oldNode = oldPool[idx];
                if (oldNode < oldToNew.size() && oldToNew[oldNode] != kMotionInvalidIndex) {
                    b.u32Indices.push_back(oldToNew[oldNode]);
                    ++newCnt;
                }
            }
        }
        r = {newCnt > 0u ? newOff : 0u, newCnt};
    };
    for (auto& nd : b.nodes) remapRange(nd.childrenRange);
    for (auto& art : b.artboards) remapRange(art.renderOrderRange);

    auto remapSurvivingRequired = [&](std::uint32_t& idx) -> bool {
        if (idx >= oldToNew.size() || oldToNew[idx] == kMotionInvalidIndex) return false;
        idx = oldToNew[idx];
        return true;
    };
    auto remapSurvivingOptional = [&](std::uint32_t& idx) -> bool {
        if (idx == kMotionInvalidIndex) return true;
        if (idx >= oldToNew.size() || oldToNew[idx] == kMotionInvalidIndex) return false;
        idx = oldToNew[idx];
        return true;
    };

    b.colliders.erase(
        std::remove_if(b.colliders.begin(), b.colliders.end(),
            [&](MotionColliderDef& c) { return !remapSurvivingRequired(c.boneNodeIdx); }),
        b.colliders.end());
    b.constraints.erase(
        std::remove_if(b.constraints.begin(), b.constraints.end(),
            [&](MotionConstraintDef& c) {
                return !remapSurvivingRequired(c.ownerNodeIdx) ||
                       !remapSurvivingRequired(c.targetNodeIdx) ||
                       !remapSurvivingOptional(c.auxNodeIdx);
            }),
        b.constraints.end());
    b.physics.erase(
        std::remove_if(b.physics.begin(), b.physics.end(),
            [&](MotionPhysicsDef& p) { return !remapSurvivingRequired(p.targetNodeIdx); }),
        b.physics.end());
    b.listeners.erase(
        std::remove_if(b.listeners.begin(), b.listeners.end(),
            [&](MotionListenerDef& l) {
                if (l.targetNodeIdx!=kMotionInvalidIndex && !remapSurvivingRequired(l.targetNodeIdx)) return true;
                return l.actionType==3u && l.inputIdx!=kMotionInvalidIndex && !remapSurvivingRequired(l.inputIdx);
            }),
        b.listeners.end());
    b.slots.erase(
        std::remove_if(b.slots.begin(), b.slots.end(),
            [&](MotionSlotDef& s) { return !remapSurvivingRequired(s.anchorNodeIdx); }),
        b.slots.end());
    b.meshes.erase(
        std::remove_if(b.meshes.begin(), b.meshes.end(),
            [&](MotionMeshDef& m) { return !remapSurvivingRequired(m.ownerNodeIdx); }),
        b.meshes.end());
    b.textPaths.erase(std::remove_if(b.textPaths.begin(),b.textPaths.end(),[&](MotionTextPathDef& tp){
        return !remapSurvivingRequired(tp.ownerNodeIdx)||!remapSurvivingRequired(tp.pathNodeIdx);
    }),b.textPaths.end());
    b.texts.erase(std::remove_if(b.texts.begin(),b.texts.end(),[&](MotionTextDef& text){
        return !remapSurvivingRequired(text.ownerNodeIdx);
    }),b.texts.end());
    for (auto& sb : b.skinBones) {
        // Preserve range offsets, the slot-zero sentinel and packed weights,
        // even when a now-orphaned palette belonged to the deleted subtree.
        if (!remapSurvivingOptional(sb.boneNodeIdx)) sb.boneNodeIdx = kMotionInvalidIndex;
    }
    // Clip references are stored in per-node ranges. Repack after deletion
    // instead of compacting the global array behind those ranges.
    std::vector<MotionClipRefDef> survivingClips;
    survivingClips.reserve(b.clipRefs.size());
    for (auto& node : b.nodes) {
        const auto old = node.clipsRange;
        node.clipsRange = {static_cast<std::uint32_t>(survivingClips.size()), 0u};
        for (std::uint32_t i = 0; i < old.count; ++i) {
            const std::size_t idx = static_cast<std::size_t>(old.offset) + i;
            if (idx >= b.clipRefs.size()) break;
            auto clip = b.clipRefs[idx];
            if (!remapSurvivingRequired(clip.sourceNodeIdx)) continue;
            survivingClips.push_back(clip);
            ++node.clipsRange.count;
        }
    }
    b.clipRefs = std::move(survivingClips);
    b.bindings.erase(
        std::remove_if(b.bindings.begin(), b.bindings.end(),
            [&](MotionBindingDef& bd) {
                return bd.targetDomain == 0u && !remapSurvivingRequired(bd.targetNodeOrSmIdx);
            }),
        b.bindings.end());

    // Filter & remap tracks and their keyframes cleanly clip-by-clip
    std::vector<MotionTrackDef> newTracks;
    std::vector<MotionKeyFrameDef> newKfs;
    newTracks.reserve(b.tracks.size());
    newKfs.reserve(b.keyFrames.size());
    for (auto& clip : b.clips) {
        const std::uint32_t newTrOff = static_cast<std::uint32_t>(newTracks.size());
        std::uint32_t newTrCnt = 0u;
        for (std::uint32_t k = 0u; k < clip.tracksRange.count; ++k) {
            const std::uint32_t ti = clip.tracksRange.offset + k;
            if (ti >= b.tracks.size()) continue;
            MotionTrackDef tr = b.tracks[ti];
            if (!remapSurvivingRequired(tr.targetNodeIdx)) continue;
            const std::uint32_t newKfOff = static_cast<std::uint32_t>(newKfs.size());
            std::uint32_t newKfCnt = 0u;
            for (std::uint32_t ki = 0u; ki < tr.keyFramesRange.count; ++ki) {
                const std::uint32_t kgi = tr.keyFramesRange.offset + ki;
                if (kgi < b.keyFrames.size()) {
                    newKfs.push_back(b.keyFrames[kgi]);
                    ++newKfCnt;
                }
            }
            tr.keyFramesRange = {newKfCnt > 0u ? newKfOff : 0u, newKfCnt};
            newTracks.push_back(tr);
            ++newTrCnt;
        }
        clip.tracksRange = {newTrCnt > 0u ? newTrOff : 0u, newTrCnt};
    }
    b.tracks = std::move(newTracks);
    b.keyFrames = std::move(newKfs);

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_AddTrack(
    motion_editor_session_t session,
    uint32_t clip_idx,
    uint32_t target_node_local_idx,
    uint16_t prop_target,
    uint32_t* out_track_global_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded || session->artboardIdx >= session->builder.artboards.size()) {
        return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    }
    auto& b = session->builder;
    clip_idx=session->ClipGlobal(clip_idx);
    if (clip_idx >= b.clips.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "clip index out of range");
    }
    const auto& ab = b.artboards[session->artboardIdx];
    if (target_node_local_idx >= ab.nodesRange.count) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "target node index out of range");
    }

    auto& clip = b.clips[clip_idx];
    const std::uint32_t insertPos = (clip.tracksRange.count > 0u)
        ? (clip.tracksRange.offset + clip.tracksRange.count)
        : static_cast<std::uint32_t>(b.tracks.size());
    if (clip.tracksRange.count == 0u) {
        clip.tracksRange.offset = insertPos;
    }

    MotionTrackDef tr{};
    tr.targetNodeIdx = ab.nodesRange.offset + target_node_local_idx;
    tr.propTarget = static_cast<MotionPropTarget>(prop_target);
    tr.valueKind = (tr.propTarget == MotionPropTarget::FillColor || tr.propTarget == MotionPropTarget::StrokeColor)
        ? MotionTrackValueKind::ColorRgba : MotionTrackValueKind::Float;
    tr.keyFramesRange = {0u, 0u};

    b.tracks.insert(b.tracks.begin() + static_cast<std::ptrdiff_t>(insertPos), tr);
    clip.tracksRange.count += 1u;

    for (std::uint32_t ci = 0u; ci < b.clips.size(); ++ci) {
        if (ci == clip_idx || b.clips[ci].tracksRange.count == 0u) continue;
        if (b.clips[ci].tracksRange.offset >= insertPos) {
            b.clips[ci].tracksRange.offset += 1u;
        }
    }

    if (out_track_global_idx) *out_track_global_idx = insertPos;

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_SetNodePositionOverride(
    motion_editor_session_t session,
    uint32_t node_local_idx,
    float x,
    float y) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (!std::isfinite(x) || !std::isfinite(y)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite node position override");
    }
    if (!session->ActiveRuntime()->SetNodePositionOverride(session->ActiveHandle(), node_local_idx, x, y)) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "SetNodePositionOverride failed");
    }
    if (session->externalWorld && session->externalNodeId.IsValid()) {
        session->externalWorld->MarkDirty(session->externalNodeId, aero::VisualDirty_Visual);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_ClearNodePositionOverride(
    motion_editor_session_t session,
    uint32_t node_local_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (!session->ActiveRuntime()->ClearNodePositionOverride(session->ActiveHandle(), node_local_idx)) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "ClearNodePositionOverride failed");
    }
    if (session->externalWorld && session->externalNodeId.IsValid()) {
        session->externalWorld->MarkDirty(session->externalNodeId, aero::VisualDirty_Visual);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_Step(motion_editor_session_t session, float dt_sec) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    UnifiedMotionRuntime* rt = session->ActiveRuntime();
    if (!rt) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "runtime unavailable");
    (void)rt->StepDeterministic(dt_sec, nullptr);
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_PlayClip(
    motion_editor_session_t session,
    uint32_t clip_idx,
    float start_time_sec) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (!session->ActiveRuntime()->PlayClip(session->ActiveHandle(), session->ClipGlobal(clip_idx), start_time_sec)) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "PlayClip failed");
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_SetPaused(motion_editor_session_t session, bool paused) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    (void)session->ActiveRuntime()->SetPaused(session->ActiveHandle(), paused);
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_SetSpeed(motion_editor_session_t session, float speed) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (!std::isfinite(speed)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite playback speed");
    }
    (void)session->ActiveRuntime()->SetSpeed(session->ActiveHandle(), speed);
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_SetInputFloat(
    motion_editor_session_t session,
    uint32_t input_idx,
    float value) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (!std::isfinite(value)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite input value");
    }
    if (!session->ActiveRuntime()->SetInputFloat(session->ActiveHandle(), input_idx, value)) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "input index out of range");
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_SetInputFloatByName(
    motion_editor_session_t session,
    const char* name,
    float value) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!name) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "name is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (!std::isfinite(value)) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "non-finite input value");
    }
    if (!session->ActiveRuntime()->SetInputFloatByName(session->ActiveHandle(), name, value)) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "input name not found");
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_FireTrigger(motion_editor_session_t session, uint32_t input_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (!session->ActiveRuntime()->FireTrigger(session->ActiveHandle(), input_idx)) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "trigger index out of range");
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_FireTriggerByName(motion_editor_session_t session, const char* name) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!name) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "name is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (!session->ActiveRuntime()->FireTriggerByName(session->ActiveHandle(), name)) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "trigger name not found");
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_ForceStateTransition(
    motion_editor_session_t session,
    uint32_t layer_idx,
    uint32_t target_state_idx,
    float override_blend_sec) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    if (!session->ActiveRuntime()->TriggerLayerTransition(
            session->ActiveHandle(), layer_idx, target_state_idx, override_blend_sec)) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "ForceStateTransition failed");
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_ScrubClip(
    motion_editor_session_t session,
    uint32_t clip_idx,
    float time_sec,
    motion_editor_node_pose_t* out_poses,
    uint32_t max_poses,
    uint32_t* out_count) {
    if (out_count) *out_count = 0u;
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");

    UnifiedMotionRuntime* rt = session->ActiveRuntime();
    const MotionInstanceHandle h = session->ActiveHandle();
    const MotionDocumentView* doc = rt->GetDocumentView(h);
    const std::uint32_t abIdx = rt->GetArtboardIndex(h);
    if (!doc || abIdx >= doc->artboards.size()) {
        return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "document view unavailable");
    }
    const auto& ab = doc->artboards[abIdx];
    const auto abNodes = doc->nodes.subspan(ab.nodesRange.offset, ab.nodesRange.count);

    std::vector<motion_editor_node_pose_t> poses(abNodes.size());
    for (std::size_t i = 0u; i < abNodes.size(); ++i) {
        motion_editor_node_pose_t& p = poses[i];
        std::memset(&p, 0, sizeof(p));
        p.node_index = static_cast<uint32_t>(i);
        p.x = abNodes[i].x;
        p.y = abNodes[i].y;
        p.rotation_rad = abNodes[i].rotationRad;
        p.scale_x = abNodes[i].scaleX;
        p.scale_y = abNodes[i].scaleY;
        p.opacity = abNodes[i].opacity;
        p.hidden = abNodes[i].hidden;
    }

    ScrubPoseSink sink(poses);
    if (!rt->EvaluateClipAt(h, session->ClipGlobal(clip_idx), time_sec, sink, /*suppressEvents=*/true)) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "EvaluateClipAt failed");
    }

    const uint32_t total = static_cast<uint32_t>(poses.size());
    if (out_count) *out_count = total;
    if (out_poses && max_poses > 0u) {
        const uint32_t n = std::min(total, max_poses);
        std::memcpy(out_poses, poses.data(), n * sizeof(motion_editor_node_pose_t));
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_SampleCubicBezier(
    float x1,
    float y1,
    float x2,
    float y2,
    uint32_t sample_count,
    float* out_y_samples) {
    if (!out_y_samples || sample_count == 0u) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "invalid curve sample buffer");
    }
    if (sample_count == 1u) {
        out_y_samples[0] = UnifiedMotionRuntime::EvaluateCubicBezier01(0.5f, x1, y1, x2, y2);
        ClearErr();
        return MOTION_EDITOR_OK;
    }
    const float invDenom = 1.0f / static_cast<float>(sample_count - 1u);
    for (uint32_t i = 0u; i < sample_count; ++i) {
        const float t = static_cast<float>(i) * invDenom;
        out_y_samples[i] = UnifiedMotionRuntime::EvaluateCubicBezier01(t, x1, y1, x2, y2);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_GetSummary(
    motion_editor_session_t session,
    motion_editor_summary_t* out_summary) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!out_summary) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "out_summary is null");
    std::memset(out_summary, 0, sizeof(*out_summary));
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");

    const UnifiedMotionRuntime* rt = session->ActiveRuntime();
    const MotionInstanceHandle h = session->ActiveHandle();
    const MotionDocumentView* doc = rt->GetDocumentView(h);
    if (!doc) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "document view unavailable");

    out_summary->artboard_count = static_cast<uint32_t>(doc->artboards.size());
    out_summary->node_count = doc->artboards[session->artboardIdx].nodesRange.count;
    out_summary->clip_count = doc->artboards[session->artboardIdx].clipsRange.count;
    out_summary->track_count = static_cast<uint32_t>(doc->tracks.size());
    out_summary->keyframe_count = static_cast<uint32_t>(doc->keyFrames.size());
    out_summary->event_count = static_cast<uint32_t>(doc->eventKeys.size());
    out_summary->collider_count = static_cast<uint32_t>(doc->colliders.size());
    out_summary->state_machine_count = doc->artboards[session->artboardIdx].stateMachinesRange.count;
    out_summary->input_count = session->stateMachineIdx<doc->stateMachines.size() ? doc->stateMachines[session->stateMachineIdx].inputsRange.count : 0u;
    out_summary->layer_count = session->stateMachineIdx<doc->stateMachines.size() ? doc->stateMachines[session->stateMachineIdx].layersRange.count : 0u;
    out_summary->schema_hash64 = doc->schemaHash64;
    out_summary->patch_revision = session->patchRevision;
    out_summary->idle_state = static_cast<uint8_t>(rt->GetInstanceIdleState(h));
    out_summary->is_attached_live = session->IsAttachedLive() ? 1u : 0u;
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_GetNodeInfo(
    motion_editor_session_t session,
    uint32_t node_local_idx,
    motion_editor_node_info_t* out_info) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!out_info) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "out_info is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    const MotionDocumentView* doc = session->ActiveRuntime()->GetDocumentView(session->ActiveHandle());
    const std::uint32_t abIdx = session->ActiveRuntime()->GetArtboardIndex(session->ActiveHandle());
    if (!doc || abIdx >= doc->artboards.size()) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no artboard");
    const auto abNodes = doc->nodes.subspan(
        doc->artboards[abIdx].nodesRange.offset, doc->artboards[abIdx].nodesRange.count);
    if (node_local_idx >= abNodes.size()) return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "node index out of range");

    const MotionNodeDef& n = abNodes[node_local_idx];
    std::memset(out_info, 0, sizeof(*out_info));
    out_info->index = node_local_idx;
    const auto nodeRange=doc->artboards[abIdx].nodesRange;
    out_info->parent_index=n.parentNodeIdx>=nodeRange.offset && n.parentNodeIdx-nodeRange.offset<nodeRange.count
        ? n.parentNodeIdx-nodeRange.offset : kMotionInvalidIndex;
    out_info->kind = static_cast<uint8_t>(n.kind);
    out_info->hidden = n.hidden;
    out_info->x = n.x;
    out_info->y = n.y;
    out_info->rotation_rad = n.rotationRad;
    out_info->scale_x = n.scaleX;
    out_info->scale_y = n.scaleY;
    out_info->opacity = n.opacity;
    CopyStrFixed(out_info->name, doc->ResolveString(n.name));
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_GetClipInfo(
    motion_editor_session_t session,
    uint32_t clip_idx,
    motion_editor_clip_info_t* out_info) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!out_info) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "out_info is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    const MotionDocumentView* doc = session->ActiveRuntime()->GetDocumentView(session->ActiveHandle());
    const auto globalClip=session->ClipGlobal(clip_idx);
    if (!doc || globalClip>=doc->clips.size()) return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "clip index out of range");

    const MotionClipDef& c = doc->clips[globalClip];
    std::memset(out_info, 0, sizeof(*out_info));
    out_info->index = clip_idx;
    out_info->duration_sec = c.durationSec;
    out_info->loop_mode = static_cast<uint8_t>(c.loopMode);
    out_info->track_offset = c.tracksRange.offset;
    out_info->track_count = c.tracksRange.count;
    out_info->event_offset = c.eventsRange.offset;
    out_info->event_count = c.eventsRange.count;
    CopyStrFixed(out_info->name, doc->ResolveString(c.name));
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_GetTrackInfo(
    motion_editor_session_t session,
    uint32_t track_global_idx,
    motion_editor_track_info_t* out_info) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!out_info) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "out_info is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    const MotionDocumentView* doc = session->ActiveRuntime()->GetDocumentView(session->ActiveHandle());
    if (!doc || track_global_idx >= doc->tracks.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "track index out of range");
    }

    const MotionTrackDef& t = doc->tracks[track_global_idx];
    std::memset(out_info, 0, sizeof(*out_info));
    out_info->index = track_global_idx;
    const auto nodeRange=doc->artboards[session->artboardIdx].nodesRange;
    out_info->target_node_index=t.targetNodeIdx>=nodeRange.offset && t.targetNodeIdx-nodeRange.offset<nodeRange.count
        ? t.targetNodeIdx-nodeRange.offset : kMotionInvalidIndex;
    out_info->prop_target = static_cast<uint16_t>(t.propTarget);
    out_info->value_kind = static_cast<uint8_t>(t.valueKind);
    out_info->keyframe_offset = t.keyFramesRange.offset;
    out_info->keyframe_count = t.keyFramesRange.count;
    out_info->spring_stiffness = t.springStiffness;
    out_info->spring_damping = t.springDamping;
    out_info->spring_mass = t.springMass;
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_GetKeyframeInfo(
    motion_editor_session_t session,
    uint32_t keyframe_global_idx,
    motion_editor_keyframe_t* out_kf) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!out_kf) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "out_kf is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    const MotionDocumentView* doc = session->ActiveRuntime()->GetDocumentView(session->ActiveHandle());
    if (!doc || keyframe_global_idx >= doc->keyFrames.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "keyframe index out of range");
    }

    const MotionKeyFrameDef& k = doc->keyFrames[keyframe_global_idx];
    out_kf->time_sec = k.timeSec;
    out_kf->scalar_value = k.scalarValue;
    out_kf->rgba_or_u32 = k.rgbaOrU32;
    out_kf->interp_kind = static_cast<uint8_t>(k.interpKind);
    out_kf->wpf_ease_kind = k.wpfEaseKind;
    out_kf->wpf_ease_mode = k.wpfEaseMode;
    out_kf->ease_param_mask = k.easeParamMask;
    out_kf->p0 = k.p0;
    out_kf->p1 = k.p1;
    out_kf->p2 = k.p2;
    out_kf->p3 = k.p3;
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_GetInputInfo(
    motion_editor_session_t session,
    uint32_t input_idx,
    motion_editor_input_info_t* out_info) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!out_info) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "out_info is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    const UnifiedMotionRuntime* rt = session->ActiveRuntime();
    const MotionInstanceHandle h = session->ActiveHandle();
    const MotionDocumentView* doc = rt->GetDocumentView(h);
    const auto range=doc && session->stateMachineIdx<doc->stateMachines.size()
        ? doc->stateMachines[session->stateMachineIdx].inputsRange : Range32{};
    if (!doc || input_idx>=range.count || range.offset+input_idx>=doc->smInputs.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "input index out of range");
    }

    const MotionSmInputDef& in = doc->smInputs[range.offset+input_idx];
    std::memset(out_info, 0, sizeof(*out_info));
    out_info->index = input_idx;
    out_info->kind = static_cast<uint8_t>(in.kind);
    out_info->default_value = in.defaultValue;
    out_info->current_value = rt->GetInputFloat(h, input_idx, in.defaultValue);
    CopyStrFixed(out_info->name, doc->ResolveString(in.name));
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_GetColliderInfo(
    motion_editor_session_t session,
    uint32_t collider_idx,
    motion_editor_collider_t* out_col) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (!out_col) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "out_col is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    const MotionDocumentView* doc = session->ActiveRuntime()->GetDocumentView(session->ActiveHandle());
    if (!doc || collider_idx >= doc->colliders.size()) {
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "collider index out of range");
    }

    const MotionColliderDef& c = doc->colliders[collider_idx];
    std::memset(out_col, 0, sizeof(*out_col));
    out_col->index = collider_idx;
    out_col->bone_node_index = c.boneNodeIdx;
    out_col->shape = static_cast<uint8_t>(c.shape);
    out_col->role = c.role;
    out_col->layer_mask = c.layerMask;
    out_col->offset_x = c.offsetX;
    out_col->offset_y = c.offsetY;
    out_col->half_w = c.halfW;
    out_col->half_h = c.halfH;
    out_col->rotation_rad = c.rotationRad;
    CopyStrFixed(out_col->name, doc->ResolveString(c.name));
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_QueryLayerStates(
    motion_editor_session_t session,
    motion_editor_layer_state_t* out_layers,
    uint32_t max_layers,
    uint32_t* out_count) {
    if (out_count) *out_count = 0u;
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");

    const UnifiedMotionRuntime* rt = session->ActiveRuntime();
    const MotionInstanceHandle h = session->ActiveHandle();
    const MotionDocumentView* doc = rt->GetDocumentView(h);
    if (!doc) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "document view unavailable");

    std::vector<MotionLayerRuntimeState> raw(std::max<std::size_t>(doc->smLayers.size(), 1u));
    const std::size_t count = rt->QueryLayerStates(h, raw.data(), raw.size());
    if (out_count) *out_count = static_cast<uint32_t>(count);

    if (out_layers && max_layers > 0u) {
        const std::size_t n = std::min<std::size_t>(count, max_layers);
        for (std::size_t i = 0u; i < n; ++i) {
            const MotionLayerRuntimeState& s = raw[i];
            motion_editor_layer_state_t& d = out_layers[i];
            std::memset(&d, 0, sizeof(d));
            d.layer_index = s.layerIdx;
            d.current_state_index = s.currentStateIdx;
            d.previous_state_index = s.previousStateIdx;
            d.active_transition_index = s.activeTransitionIdx;
            d.state_time_sec = s.stateTimeSec;
            d.previous_state_time_sec = s.previousStateTimeSec;
            d.transition_elapsed_sec = s.transitionElapsedSec;
            d.transition_duration_sec = s.transitionDurationSec;
            d.blend_alpha = s.blendAlpha;
            d.layer_weight = s.layerWeight;
            d.state_finished = s.stateFinished ? 1u : 0u;

            if (s.layerIdx < doc->smLayers.size()) {
                const auto& ly = doc->smLayers[s.layerIdx];
                CopyStrFixed(d.layer_name, doc->ResolveString(ly.name));
                const auto states = doc->smStates.subspan(ly.statesRange.offset, ly.statesRange.count);
                if (s.currentStateIdx < states.size()) {
                    CopyStrFixed(d.current_state_name, doc->ResolveString(states[s.currentStateIdx].name));
                }
            }
        }
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_GetEvaluatedNodes(
    motion_editor_session_t session,
    motion_editor_node_pose_t* out_poses,
    uint32_t max_poses,
    uint32_t* out_count) {
    if (out_count) *out_count = 0u;
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");

    const auto poses = session->ActiveRuntime()->GetEvaluatedNodes(session->ActiveHandle());
    const uint32_t total = static_cast<uint32_t>(poses.size());
    if (out_count) *out_count = total;

    if (out_poses && max_poses > 0u) {
        const uint32_t n = std::min(total, max_poses);
        for (uint32_t i = 0u; i < n; ++i) {
            const MotionEvaluatedNodePose& s = poses[i];
            motion_editor_node_pose_t& d = out_poses[i];
            d.node_index = i;
            d.x = s.x;
            d.y = s.y;
            d.rotation_rad = s.rotationRad;
            d.scale_x = s.scaleX;
            d.scale_y = s.scaleY;
            d.opacity = s.opacity;
            d.hidden = s.hidden ? 1u : 0u;
            d.has_fill_override = s.hasFillColorOverride ? 1u : 0u;
            d.has_stroke_override = s.hasStrokeColorOverride ? 1u : 0u;
            d.has_stroke_width_override = s.hasStrokeWidthOverride ? 1u : 0u;
            d.fill_color_rgba = s.fillColorOverride;
            d.stroke_color_rgba = s.strokeColorOverride;
            d.stroke_width = s.strokeWidthOverride;
        }
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_QueryWorldColliders(
    motion_editor_session_t session,
    motion_editor_world_collider_t* out_colliders,
    uint32_t max_colliders,
    uint32_t* out_count) {
    if (out_count) *out_count = 0u;
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");

    std::vector<MotionWorldCollider> cols;
    session->ActiveRuntime()->CollectWorldColliders(
        session->ActiveHandle(), 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, cols);

    const uint32_t total = static_cast<uint32_t>(cols.size());
    if (out_count) *out_count = total;

    if (out_colliders && max_colliders > 0u) {
        const uint32_t n = std::min(total, max_colliders);
        for (uint32_t i = 0u; i < n; ++i) {
            const MotionWorldCollider& s = cols[i];
            motion_editor_world_collider_t& d = out_colliders[i];
            std::memset(&d, 0, sizeof(d));
            d.collider_index = s.colliderIdx;
            d.bone_node_index = s.boneNodeIdx;
            d.shape = static_cast<uint8_t>(s.shape);
            d.role = s.role;
            d.layer_mask = s.layerMask;
            d.center_x = s.centerX;
            d.center_y = s.centerY;
            d.axis_xx = s.axisXX;
            d.axis_xy = s.axisXY;
            d.axis_yx = s.axisYX;
            d.axis_yy = s.axisYY;
            d.half_w = s.halfW;
            d.half_h = s.halfH;
            d.aabb_min_x = s.aabbMinX;
            d.aabb_min_y = s.aabbMinY;
            d.aabb_max_x = s.aabbMaxX;
            d.aabb_max_y = s.aabbMaxY;
            CopyStrFixed(d.name, s.name);
        }
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_ConsumeEvents(
    motion_editor_session_t session,
    motion_editor_event_key_t* out_events,
    uint32_t max_events,
    uint32_t* out_count) {
    if (out_count) *out_count = 0u;
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    std::lock_guard<std::mutex> lock(session->mutex);
    if (!session->loaded) return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");

    UnifiedMotionRuntime* rt = session->ActiveRuntime();
    const MotionInstanceHandle h = session->ActiveHandle();
    const std::size_t total = rt->EventCount();
    const MotionFiredEvent* evs = rt->EventsData();

    uint32_t matched = 0u;
    for (std::size_t i = 0u; i < total; ++i) {
        if (evs[i].source != h) continue;
        if (out_events && matched < max_events) {
            motion_editor_event_key_t& d = out_events[matched];
            std::memset(&d, 0, sizeof(d));
            d.event_id = evs[i].eventId;
            d.int_arg = evs[i].intArg;
            d.float_arg = evs[i].floatArg;
            CopyStrFixed(d.name, rt->ResolveEventString(h, evs[i].name));
            CopyStrFixed(d.string_arg, rt->ResolveEventString(h, evs[i].stringArg));
        }
        ++matched;
    }
    if (!session->IsAttachedLive()) {
        rt->ClearEvents();
    }
    if (out_count) *out_count = matched;
    ClearErr();
    return MOTION_EDITOR_OK;
}

} // extern "C"
