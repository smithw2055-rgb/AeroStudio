#include "aero_studio/editors/MotionAuthoringController.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>

namespace aero_studio {
namespace {

constexpr float kAnim2dArtboardSize = 512.0f;
constexpr float kAnim2dArtboardHalf = 256.0f;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

class Anim2dTextSnapshotCommand final : public IEditorCommand {
public:
    Anim2dTextSnapshotCommand(
        std::string description,
        std::string beforeText,
        std::string afterText,
        std::function<bool(std::string_view)> applyFn,
        std::string mergeKey = {},
        bool alreadyAppliedOnce = false)
        : description_(std::move(description)),
          beforeText_(std::move(beforeText)),
          afterText_(std::move(afterText)),
          applyFn_(std::move(applyFn)),
          mergeKey_(std::move(mergeKey)),
          alreadyAppliedOnce_(alreadyAppliedOnce) {}

    bool Execute() override {
        if (alreadyAppliedOnce_) {
            alreadyAppliedOnce_ = false;
            return true;
        }
        return applyFn_ ? applyFn_(afterText_) : false;
    }

    void Undo() override {
        if (applyFn_) {
            (void)applyFn_(beforeText_);
        }
    }

    [[nodiscard]] std::string Description() const override { return description_; }
    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }

    bool TryMergeWith(const IEditorCommand& newerCmd) override {
        if (mergeKey_.empty()) return false;
        const auto* other = dynamic_cast<const Anim2dTextSnapshotCommand*>(&newerCmd);
        if (!other || other->mergeKey_ != mergeKey_) return false;
        afterText_ = other->afterText_;
        description_ = other->description_;
        return true;
    }

private:
    std::string description_;
    std::string beforeText_;
    std::string afterText_;
    std::function<bool(std::string_view)> applyFn_;
    std::string mergeKey_;
    bool alreadyAppliedOnce_ = false;
};

[[nodiscard]] std::string ToLowerStr(std::string_view sv) {
    std::string s(sv);
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

[[nodiscard]] const char* CondOpLabel2D(aero_engine::anim2d::Anim2DCondOp op) noexcept {
    return aero_engine::anim2d::CondOpToString(op);
}

} // namespace

bool MotionAuthoringController::CreateBlankAnim2dDocument(
    std::string_view actorName,
    float pixelsPerUnit,
    float defaultFps,
    std::string* outError) {
    DetachLive();
    auto asset = std::make_shared<aero_engine::anim2d::Anim2DControllerAsset>();
    asset->name = actorName.empty() ? "NewActor2D" : std::string(actorName);
    asset->pixelsPerUnit = std::max(1.0f, pixelsPerUnit);
    asset->defaultFps = std::max(0.1f, defaultFps);
    asset->defaultState = "Idle";
    asset->defaultMaterial = "default";

    aero_engine::anim2d::Anim2DMaterialDef mat{};
    mat.name = "default";
    asset->materials.push_back(mat);

    aero_engine::anim2d::Anim2DClipDef clip{};
    clip.name = "Idle";
    clip.materialName = "default";
    clip.dirMode = aero_engine::anim2d::Anim2DDirectionMode::Single;
    clip.loopMode = aero_engine::anim2d::Anim2DLoopMode::Loop;
    clip.fps = asset->defaultFps;
    aero_engine::anim2d::Anim2DFrameDef fr{};
    fr.dirs.push_back(aero_engine::anim2d::Anim2DSpriteSample{"default", "", false, false, 0.5f, 0.5f, 0.0f, 0.0f});
    clip.frames.push_back(std::move(fr));
    asset->clips.push_back(std::move(clip));

    aero_engine::anim2d::Anim2DSmParamDef pMoveX{};
    pMoveX.name = "MoveX";
    pMoveX.kind = aero_engine::anim2d::Anim2DParamKind::Float;
    pMoveX.defaultValue = 0.0f;
    asset->params.push_back(std::move(pMoveX));

    aero_engine::anim2d::Anim2DSmParamDef pMoveY{};
    pMoveY.name = "MoveY";
    pMoveY.kind = aero_engine::anim2d::Anim2DParamKind::Float;
    pMoveY.defaultValue = -1.0f;
    asset->params.push_back(std::move(pMoveY));

    aero_engine::anim2d::Anim2DSmLayerDef baseLay{};
    baseLay.name = "Base";
    baseLay.entryState = "Idle";
    baseLay.defaultWeight = 1.0f;
    baseLay.enabled = true;
    baseLay.blendMode = aero_engine::anim2d::Anim2DLayerBlendMode::Override;
    aero_engine::anim2d::Anim2DSmStateDef stBaseAny{};
    stBaseAny.name = "AnyState";
    stBaseAny.kind = aero_engine::anim2d::Anim2DSmStateKind::AnyState;
    stBaseAny.editorX = 60.0f;
    stBaseAny.editorY = 240.0f;
    baseLay.states.push_back(std::move(stBaseAny));
    aero_engine::anim2d::Anim2DSmStateDef stIdle{};
    stIdle.name = "Idle";
    stIdle.kind = aero_engine::anim2d::Anim2DSmStateKind::Clip;
    stIdle.clipName = "Idle";
    stIdle.editorX = 220.0f;
    stIdle.editorY = 120.0f;
    baseLay.states.push_back(std::move(stIdle));
    asset->layers.push_back(std::move(baseLay));

    aero_engine::anim2d::Anim2DSmLayerDef ovLay{};
    ovLay.name = "Overlay";
    ovLay.entryState = "Empty";
    ovLay.defaultWeight = 1.0f;
    ovLay.enabled = true;
    ovLay.blendMode = aero_engine::anim2d::Anim2DLayerBlendMode::Additive;
    aero_engine::anim2d::Anim2DSmStateDef stOvAny{};
    stOvAny.name = "AnyState";
    stOvAny.kind = aero_engine::anim2d::Anim2DSmStateKind::AnyState;
    stOvAny.editorX = 60.0f;
    stOvAny.editorY = 240.0f;
    ovLay.states.push_back(std::move(stOvAny));
    aero_engine::anim2d::Anim2DSmStateDef stEmpty{};
    stEmpty.name = "Empty";
    stEmpty.kind = aero_engine::anim2d::Anim2DSmStateKind::Empty;
    stEmpty.editorX = 220.0f;
    stEmpty.editorY = 120.0f;
    ovLay.states.push_back(std::move(stEmpty));
    asset->layers.push_back(std::move(ovLay));

    asset->RebuildLookup();

    activeFormat_ = MotionDocumentFormat::Anim2D;
    anim2dAsset_ = std::move(asset);
    anim2dPatchRevision_ = 1u;
    loaded_ = true;
    playing_ = false;
    autoKeyEnabled_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    activeLayerIdx_ = 0u;
    selectedNodeIdx_ = 0u;
    selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
    scrubPoseActive_ = false;
    activeFilePath_.clear();
    lastDiagnostics_.clear();
    Anim2dRebuildRuntime();
    if (outError) outError->clear();
    return true;
}

bool MotionAuthoringController::LoadAnim2dFile(
    const std::filesystem::path& path,
    std::string* outError) {
    auto loaded = std::make_shared<aero_engine::anim2d::Anim2DControllerAsset>();
    if (!aero_engine::anim2d::Anim2DControllerAsset::LoadFromFile(path, *loaded, outError)) {
        return false;
    }
    DetachLive();
    activeFormat_ = MotionDocumentFormat::Anim2D;
    anim2dAsset_ = std::move(loaded);
    anim2dPatchRevision_ = 1u;
    loaded_ = true;
    playing_ = false;
    autoKeyEnabled_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    activeLayerIdx_ = 0u;
    selectedNodeIdx_ = 0u;
    selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
    scrubPoseActive_ = false;
    activeFilePath_ = path;
    lastDiagnostics_.clear();
    Anim2dRebuildRuntime();
    return true;
}

bool MotionAuthoringController::LoadAnim2dText(
    std::string_view text,
    std::string* outError) {
    auto loaded = std::make_shared<aero_engine::anim2d::Anim2DControllerAsset>();
    if (!aero_engine::anim2d::Anim2DControllerAsset::ParseFromText(text, *loaded, outError)) {
        return false;
    }
    DetachLive();
    activeFormat_ = MotionDocumentFormat::Anim2D;
    anim2dAsset_ = std::move(loaded);
    anim2dPatchRevision_ = 1u;
    loaded_ = true;
    playing_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    activeLayerIdx_ = 0u;
    selectedNodeIdx_ = 0u;
    selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
    scrubPoseActive_ = false;
    lastDiagnostics_.clear();
    Anim2dRebuildRuntime();
    return true;
}

const aero_engine::anim2d::Anim2DEvaluatedPose* MotionAuthoringController::GetAnim2DEvaluatedPose() const noexcept {
    if (!IsAnim2d() || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return nullptr;
    return anim2dRuntime_->GetEvaluatedPose(anim2dInstance_);
}

bool MotionAuthoringController::SetAnim2DDirectionIndex(std::int32_t dir32) {
    anim2dDir32_ = ((dir32 % 32) + 32) % 32;
    if (!IsAnim2d() || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return false;
    return anim2dRuntime_->SetDirectionIndex(anim2dInstance_, anim2dDir32_);
}

bool MotionAuthoringController::Anim2dRestoreText(std::string_view text) {
    auto parsed = std::make_shared<aero_engine::anim2d::Anim2DControllerAsset>();
    if (!aero_engine::anim2d::Anim2DControllerAsset::ParseFromText(text, *parsed, nullptr)) {
        return false;
    }
    anim2dAsset_ = std::move(parsed);
    ++anim2dPatchRevision_;
    Anim2dRebuildRuntime();
    return true;
}

bool MotionAuthoringController::Anim2dCommitAsset(
    std::string description,
    aero_engine::anim2d::Anim2DControllerAsset nextAsset,
    std::string beforeText,
    std::string mergeKey) {
    nextAsset.RebuildLookup();
    const std::string afterText = nextAsset.SerializeToText();
    auto applied = std::make_shared<aero_engine::anim2d::Anim2DControllerAsset>(std::move(nextAsset));
    anim2dAsset_ = applied;
    ++anim2dPatchRevision_;
    Anim2dRebuildRuntime();

    return transactionBus_.Commit(std::make_unique<Anim2dTextSnapshotCommand>(
        std::move(description),
        std::move(beforeText),
        afterText,
        [this](std::string_view txt) { return Anim2dRestoreText(txt); },
        std::move(mergeKey),
        /*alreadyAppliedOnce=*/true));
}

void MotionAuthoringController::Anim2dRebuildRuntime() {
    if (!anim2dRuntime_) {
        anim2dRuntime_ = std::make_unique<aero_engine::anim2d::Anim2DRuntime>();
    }
    if (anim2dInstance_.IsValid()) {
        if (!anim2dRuntime_->SwapAsset(anim2dInstance_, anim2dAsset_)) {
            anim2dRuntime_->DestroyInstanceDeferred(anim2dInstance_);
            anim2dRuntime_->FlushDeferredDestroys();
            anim2dInstance_ = anim2dRuntime_->CreateInstance(anim2dAsset_);
        }
    } else if (anim2dAsset_) {
        anim2dInstance_ = anim2dRuntime_->CreateInstance(anim2dAsset_);
    }
    if (anim2dRuntime_ && anim2dInstance_.IsValid()) {
        (void)anim2dRuntime_->SetDirectionIndex(anim2dInstance_, anim2dDir32_);
        (void)anim2dRuntime_->SetSpeed(anim2dInstance_, speed_);
        (void)anim2dRuntime_->SetPaused(anim2dInstance_, !playing_);
        if (scrubPoseActive_ && anim2dAsset_ && scrubClipIdx_ < anim2dAsset_->clips.size()) {
            (void)anim2dRuntime_->EvaluateClipAt(anim2dInstance_, scrubClipIdx_, scrubTimeSec_);
        }
    }
}

bool MotionAuthoringController::Anim2dStep(float dtSec, std::vector<MotionEventKeyView>* outFiredEvents) {
    if (!IsAnim2d() || !anim2dRuntime_ || !anim2dInstance_.IsValid() || !anim2dAsset_) return false;
    const float clampedDt = std::max(0.0f, dtSec);
    if (scrubPoseActive_ && playing_) {
        const float prevT = currentTimeSec_;
        const float rawNext = prevT + clampedDt * speed_;
        if (scrubClipIdx_ < anim2dAsset_->clips.size()) {
            const auto& cl = anim2dAsset_->clips[scrubClipIdx_];
            const float dur = std::max(cl.cachedDurationSec, 1e-4f);
            bool wrapped = false;
            if (cl.loopMode == aero_engine::anim2d::Anim2DLoopMode::Loop) {
                const float modT = std::fmod(rawNext, dur);
                if (rawNext >= dur) wrapped = true;
                currentTimeSec_ = modT;
            } else if (cl.loopMode == aero_engine::anim2d::Anim2DLoopMode::OneShot && rawNext >= dur) {
                currentTimeSec_ = dur;
                playing_ = false;
            } else {
                currentTimeSec_ = rawNext;
            }
            scrubTimeSec_ = currentTimeSec_;
            (void)anim2dRuntime_->EvaluateClipAt(anim2dInstance_, scrubClipIdx_, scrubTimeSec_);
            if (outFiredEvents) {
                outFiredEvents->clear();
                for (std::uint32_t ei = 0u; ei < static_cast<std::uint32_t>(cl.events.size()); ++ei) {
                    const auto& ev = cl.events[ei];
                    const bool hit = wrapped
                        ? (ev.timeSec > prevT || ev.timeSec <= currentTimeSec_)
                        : ((prevT <= 1e-6f ? (ev.timeSec >= prevT) : (ev.timeSec > prevT)) &&
                           ev.timeSec <= currentTimeSec_);
                    if (hit) {
                        MotionEventKeyView mv{};
                        mv.localIndex = ei;
                        mv.eventId = ei;
                        mv.timeSec = ev.timeSec;
                        mv.intArg = ev.intArg;
                        mv.floatArg = ev.floatArg;
                        mv.name = ev.name;
                        mv.stringArg = ev.stringArg;
                        outFiredEvents->push_back(std::move(mv));
                    }
                }
            }
        }
        return true;
    }

    (void)anim2dRuntime_->SetPaused(anim2dInstance_, !playing_);
    (void)anim2dRuntime_->SetSpeed(anim2dInstance_, speed_);
    if (!anim2dRuntime_->StepDeterministic(clampedDt)) return false;
    currentTimeSec_ += clampedDt * speed_;

    if (outFiredEvents) {
        outFiredEvents->clear();
        const std::size_t n = anim2dRuntime_->EventCount();
        const auto* evs = anim2dRuntime_->EventsData();
        for (std::size_t i = 0u; i < n; ++i) {
            MotionEventKeyView v{};
            v.localIndex = static_cast<std::uint32_t>(i);
            v.timeSec = evs[i].timeSec;
            v.intArg = evs[i].intArg;
            v.floatArg = evs[i].floatArg;
            v.name = evs[i].name;
            v.stringArg = evs[i].stringArg;
            outFiredEvents->push_back(std::move(v));
        }
        anim2dRuntime_->ClearEvents();
    }
    return true;
}

bool MotionAuthoringController::Anim2dScrubClip(std::uint32_t clipIdx, float timeSec) {
    if (!IsAnim2d() || !anim2dRuntime_ || !anim2dInstance_.IsValid() || !anim2dAsset_) return false;
    if (clipIdx >= anim2dAsset_->clips.size()) return false;
    const float clampedT = std::max(0.0f, timeSec);
    if (!anim2dRuntime_->EvaluateClipAt(anim2dInstance_, clipIdx, clampedT)) return false;
    activeClipIdx_ = clipIdx;
    currentTimeSec_ = clampedT;
    scrubPoseActive_ = true;
    scrubClipIdx_ = clipIdx;
    scrubTimeSec_ = clampedT;
    return true;
}

bool MotionAuthoringController::Anim2dSelectClip(std::uint32_t clipIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    activeClipIdx_ = clipIdx;
    activeLocalTrackIdx_ = 0u;
    currentTimeSec_ = 0.0f;
    scrubPoseActive_ = true;
    scrubClipIdx_ = clipIdx;
    scrubTimeSec_ = 0.0f;
    if (anim2dRuntime_ && anim2dInstance_.IsValid()) {
        (void)anim2dRuntime_->EvaluateClipAt(anim2dInstance_, clipIdx, 0.0f);
    }
    return true;
}

bool MotionAuthoringController::Anim2dSetInputFloat(std::uint32_t inputIdx, float value) {
    if (!IsAnim2d() || !anim2dAsset_ || inputIdx >= anim2dAsset_->params.size()) return false;
    return Anim2dSetInputFloatByName(anim2dAsset_->params[inputIdx].name, value);
}

bool MotionAuthoringController::Anim2dSetInputFloatByName(std::string_view name, float value) {
    if (!IsAnim2d() || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return false;
    scrubPoseActive_ = false;
    return anim2dRuntime_->SetFloat(anim2dInstance_, name, value);
}

bool MotionAuthoringController::Anim2dFireTrigger(std::uint32_t inputIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || inputIdx >= anim2dAsset_->params.size()) return false;
    return Anim2dFireTriggerByName(anim2dAsset_->params[inputIdx].name);
}

bool MotionAuthoringController::Anim2dFireTriggerByName(std::string_view name) {
    if (!IsAnim2d() || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return false;
    scrubPoseActive_ = false;
    return anim2dRuntime_->FireTrigger(anim2dInstance_, name);
}

bool MotionAuthoringController::Anim2dForceStateTransition(std::uint32_t layerIdx, std::uint32_t targetStateIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return false;
    if (layerIdx >= anim2dAsset_->layers.size()) return false;
    const auto& states = anim2dAsset_->layers[layerIdx].states;
    if (targetStateIdx >= states.size()) return false;
    scrubPoseActive_ = false;
    return anim2dRuntime_->PlayState(anim2dInstance_, states[targetStateIdx].name, 0.0f);
}

MotionSummaryView MotionAuthoringController::Anim2dGetSummary() const {
    MotionSummaryView sum{};
    if (!IsAnim2d() || !anim2dAsset_) return sum;
    sum.artboardCount = 1u;
    if (!anim2dAsset_->parts.empty()) {
        sum.nodeCount = static_cast<std::uint32_t>(anim2dAsset_->parts.size());
    } else {
        sum.nodeCount = 1u + static_cast<std::uint32_t>(anim2dAsset_->defaultSockets.size());
    }
    sum.clipCount = static_cast<std::uint32_t>(anim2dAsset_->clips.size());
    if (activeClipIdx_ < anim2dAsset_->clips.size()) {
        const auto& actClip = anim2dAsset_->clips[activeClipIdx_];
        sum.trackCount = (!actClip.partTracks.empty())
            ? static_cast<std::uint32_t>(actClip.partTracks.size())
            : (1u + static_cast<std::uint32_t>(anim2dAsset_->defaultSockets.size()));
    }
    std::uint32_t evCnt = 0u, colCnt = 0u;
    for (const auto& c : anim2dAsset_->clips) {
        evCnt += static_cast<std::uint32_t>(c.events.size());
        colCnt += static_cast<std::uint32_t>(c.colliders.size());
    }
    sum.eventCount = evCnt;
    sum.colliderCount = colCnt;
    sum.stateMachineCount = anim2dAsset_->layers.empty() ? 0u : 1u;
    sum.inputCount = static_cast<std::uint32_t>(anim2dAsset_->params.size());
    sum.layerCount = static_cast<std::uint32_t>(anim2dAsset_->layers.size());
    sum.patchRevision = anim2dPatchRevision_;
    sum.isAttachedLive = (anim2dRuntime_ && anim2dInstance_.IsValid());
    return sum;
}

std::vector<MotionNodeView> MotionAuthoringController::Anim2dGetNodes() const {
    std::vector<MotionNodeView> out;
    if (!IsAnim2d() || !anim2dAsset_) return out;
    const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);

    if (!anim2dAsset_->parts.empty()) {
        out.reserve(anim2dAsset_->parts.size());
        auto mapPartKind = [](aero_engine::anim2d::Anim2DPartKind pk) -> std::uint8_t {
            switch (pk) {
            case aero_engine::anim2d::Anim2DPartKind::Root: return 0u;
            case aero_engine::anim2d::Anim2DPartKind::Sprite: return 3u;
            case aero_engine::anim2d::Anim2DPartKind::AnimatedSprite: return 4u;
            case aero_engine::anim2d::Anim2DPartKind::Socket: return 6u;
            case aero_engine::anim2d::Anim2DPartKind::Hitbox: return 5u;
            case aero_engine::anim2d::Anim2DPartKind::AnimationPlayer: return 7u;
            case aero_engine::anim2d::Anim2DPartKind::AnimationTree: return 8u;
            }
            return 4u;
        };
        for (std::uint32_t pi = 0u; pi < static_cast<std::uint32_t>(anim2dAsset_->parts.size()); ++pi) {
            const auto& pt = anim2dAsset_->parts[pi];
            MotionNodeView nv{};
            nv.index = pi;
            nv.parentIndex = (pt.compiledParentIdx < anim2dAsset_->parts.size())
                ? pt.compiledParentIdx
                : MOTION_EDITOR_INVALID_INDEX;
            nv.kind = mapPartKind(pt.kind);
            nv.hidden = !pt.visible;
            nv.x = kAnim2dArtboardHalf + pt.x * ppu;
            nv.y = kAnim2dArtboardHalf - pt.y * ppu;
            nv.rotationRad = -pt.rotationDeg * kDegToRad;
            nv.scaleX = pt.scaleX;
            nv.scaleY = pt.scaleY;
            nv.opacity = 1.0f;
            nv.name = pt.name;
            out.push_back(std::move(nv));
        }
        return out;
    }

    MotionNodeView body{};
    body.index = 0u;
    body.parentIndex = MOTION_EDITOR_INVALID_INDEX;
    body.kind = 4u; // Slot / Sprite Body
    body.hidden = false;
    body.x = kAnim2dArtboardHalf;
    body.y = kAnim2dArtboardHalf;
    body.rotationRad = 0.0f;
    body.scaleX = 1.0f;
    body.scaleY = 1.0f;
    body.opacity = 1.0f;
    body.name = anim2dAsset_->name.empty() ? "Body" : anim2dAsset_->name;
    out.push_back(std::move(body));

    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(anim2dAsset_->defaultSockets.size()); ++i) {
        const auto& sk = anim2dAsset_->defaultSockets[i];
        MotionNodeView nv{};
        nv.index = 1u + i;
        nv.parentIndex = 0u;
        nv.kind = 3u; // Group/Bone/Socket marker
        nv.hidden = !sk.visible;
        nv.x = kAnim2dArtboardHalf + sk.x * ppu;
        nv.y = kAnim2dArtboardHalf - sk.y * ppu;
        nv.rotationRad = -sk.rotationDeg * kDegToRad;
        nv.scaleX = sk.scaleX;
        nv.scaleY = sk.scaleY;
        nv.opacity = 1.0f;
        nv.name = sk.socketName;
        out.push_back(std::move(nv));
    }
    return out;
}

std::vector<motion_editor_node_pose_t> MotionAuthoringController::Anim2dGetEvaluatedNodes() const {
    std::vector<motion_editor_node_pose_t> out;
    if (!IsAnim2d() || !anim2dAsset_) return out;
    const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);
    const auto* pose = GetAnim2DEvaluatedPose();

    if (!anim2dAsset_->parts.empty()) {
        out.reserve(anim2dAsset_->parts.size());
        const bool hasEvalParts = (pose != nullptr) && (pose->parts.size() == anim2dAsset_->parts.size());
        for (std::uint32_t pi = 0u; pi < static_cast<std::uint32_t>(anim2dAsset_->parts.size()); ++pi) {
            motion_editor_node_pose_t p{};
            p.node_index = pi;
            p.opacity = 1.0f;
            if (hasEvalParts) {
                const auto& ep = pose->parts[pi];
                p.x = kAnim2dArtboardHalf + ep.worldX * ppu;
                p.y = kAnim2dArtboardHalf - ep.worldY * ppu;
                p.rotation_rad = -ep.worldRotationDeg * kDegToRad;
                p.scale_x = ep.worldScaleX;
                p.scale_y = ep.worldScaleY;
                p.hidden = ep.visible ? 0u : 1u;
            } else {
                const auto& pt = anim2dAsset_->parts[pi];
                p.x = kAnim2dArtboardHalf + pt.x * ppu;
                p.y = kAnim2dArtboardHalf - pt.y * ppu;
                p.rotation_rad = -pt.rotationDeg * kDegToRad;
                p.scale_x = pt.scaleX;
                p.scale_y = pt.scaleY;
                p.hidden = pt.visible ? 0u : 1u;
            }
            out.push_back(p);
        }
        return out;
    }

    motion_editor_node_pose_t bodyPose{};
    bodyPose.node_index = 0u;
    bodyPose.x = kAnim2dArtboardHalf;
    bodyPose.y = kAnim2dArtboardHalf;
    bodyPose.rotation_rad = 0.0f;
    bodyPose.scale_x = 1.0f;
    bodyPose.scale_y = 1.0f;
    bodyPose.opacity = 1.0f;
    bodyPose.hidden = 0u;
    out.push_back(bodyPose);

    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(anim2dAsset_->defaultSockets.size()); ++i) {
        const auto& defSk = anim2dAsset_->defaultSockets[i];
        motion_editor_node_pose_t p{};
        p.node_index = 1u + i;
        p.x = kAnim2dArtboardHalf + defSk.x * ppu;
        p.y = kAnim2dArtboardHalf - defSk.y * ppu;
        p.rotation_rad = -defSk.rotationDeg * kDegToRad;
        p.scale_x = defSk.scaleX;
        p.scale_y = defSk.scaleY;
        p.opacity = 1.0f;
        p.hidden = defSk.visible ? 0u : 1u;
        if (pose) {
            for (const auto& esk : pose->sockets) {
                if (esk.name == defSk.socketName) {
                    p.x = kAnim2dArtboardHalf + esk.localX * ppu;
                    p.y = kAnim2dArtboardHalf - esk.localY * ppu;
                    p.rotation_rad = -esk.rotationDeg * kDegToRad;
                    p.scale_x = esk.scaleX;
                    p.scale_y = esk.scaleY;
                    p.hidden = esk.visible ? 0u : 1u;
                    break;
                }
            }
        }
        out.push_back(p);
    }
    return out;
}

std::vector<MotionClipView> MotionAuthoringController::Anim2dGetClips() const {
    std::vector<MotionClipView> out;
    if (!IsAnim2d() || !anim2dAsset_) return out;
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(anim2dAsset_->clips.size()); ++i) {
        const auto& c = anim2dAsset_->clips[i];
        MotionClipView cv{};
        cv.index = i;
        cv.durationSec = c.cachedDurationSec;
        cv.fps = c.fps;
        cv.loopMode = static_cast<std::uint8_t>(c.loopMode);
        cv.eventCount = static_cast<std::uint32_t>(c.events.size());
        cv.name = c.name;
        cv.groupName = c.groupName;
        out.push_back(std::move(cv));
    }
    return out;
}

std::vector<MotionSpriteFrameView> MotionAuthoringController::Anim2dGetSpriteFrames() const {
    std::vector<MotionSpriteFrameView> out;
    if (!IsAnim2d() || !anim2dAsset_) return out;
    if (activeClipIdx_ >= anim2dAsset_->clips.size()) return out;
    const auto& clip = anim2dAsset_->clips[activeClipIdx_];
    out.reserve(clip.frames.size());
    for (std::uint32_t fi = 0u; fi < static_cast<std::uint32_t>(clip.frames.size()); ++fi) {
        const auto& fr = clip.frames[fi];
        MotionSpriteFrameView v{};
        v.index = fi;
        v.ownerNodeIndex = 0u;
        std::uint32_t dirSlot = 0u;
        bool mirrorX = false;
        if (!fr.dirs.empty()) {
            aero_engine::anim2d::Anim2DControllerAsset::MapDir32ToSlot(
                clip.dirMode, anim2dDir32_, static_cast<std::uint32_t>(fr.dirs.size()), dirSlot, mirrorX);
            const auto& smp = fr.dirs[dirSlot];
            v.pivotX = smp.pivotX;
            v.pivotY = smp.pivotY;
            v.flipFlags = ((smp.flipX ^ mirrorX) ? 1u : 0u) | (smp.flipY ? 2u : 0u);
            v.sliceName = smp.sliceName;
            const std::string_view effMat = !smp.materialName.empty()
                ? std::string_view(smp.materialName)
                : (!clip.materialName.empty() ? std::string_view(clip.materialName) : std::string_view(anim2dAsset_->defaultMaterial));
            const std::uint32_t matIdx = anim2dAsset_->FindMaterialIndex(effMat);
            if (matIdx < anim2dAsset_->materials.size()) {
                v.textureUri = anim2dAsset_->materials[matIdx].baseColorPath;
            }
        }
        out.push_back(std::move(v));
    }
    return out;
}

std::uint32_t MotionAuthoringController::Anim2dFrameIndexAtTime(std::uint32_t clipIdx, float timeSec) const {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return 0u;
    const auto& clip = anim2dAsset_->clips[clipIdx];
    if (clip.frames.empty()) return 0u;
    const float defaultDur = 1.0f / std::max(0.1f, clip.fps);
    float acc = 0.0f;
    for (std::uint32_t fi = 0u; fi < static_cast<std::uint32_t>(clip.frames.size()); ++fi) {
        const float fd = (clip.frames[fi].durationSec > 0.0f) ? clip.frames[fi].durationSec : defaultDur;
        acc += fd;
        if (timeSec + 1e-5f < acc) return fi;
    }
    return static_cast<std::uint32_t>(clip.frames.size() - 1u);
}

float MotionAuthoringController::Anim2dFrameStartTime(std::uint32_t clipIdx, std::uint32_t frameIdx) const {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return 0.0f;
    const auto& clip = anim2dAsset_->clips[clipIdx];
    const float defaultDur = 1.0f / std::max(0.1f, clip.fps);
    float acc = 0.0f;
    const std::uint32_t limit = std::min<std::uint32_t>(frameIdx, static_cast<std::uint32_t>(clip.frames.size()));
    for (std::uint32_t fi = 0u; fi < limit; ++fi) {
        acc += (clip.frames[fi].durationSec > 0.0f) ? clip.frames[fi].durationSec : defaultDur;
    }
    return acc;
}

std::uint32_t MotionAuthoringController::Anim2dCurrentDirSlot(std::uint32_t clipIdx, std::uint32_t frameIdx) const {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return 0u;
    const auto& clip = anim2dAsset_->clips[clipIdx];
    std::uint32_t avail = aero_engine::anim2d::Anim2DControllerAsset::ExpectedDirSlotCount(clip.dirMode);
    if (frameIdx < clip.frames.size() && !clip.frames[frameIdx].dirs.empty()) {
        avail = static_cast<std::uint32_t>(clip.frames[frameIdx].dirs.size());
    }
    std::uint32_t dirSlot = 0u;
    bool mirrorX = false;
    aero_engine::anim2d::Anim2DControllerAsset::MapDir32ToSlot(clip.dirMode, anim2dDir32_, avail, dirSlot, mirrorX);
    return dirSlot;
}

namespace {
struct Anim2dResolvedSocketKeyRef {
    std::uint32_t rawSocketIdx = 0u;
    std::int32_t frameIndex = -1;
    std::int32_t dirIndex = -1;
    float timeSec = 0.0f;
    float scalarVal = 0.0f;
};

[[nodiscard]] std::vector<Anim2dResolvedSocketKeyRef> CollectResolvedSocketKeysForTrack(
    const aero_engine::anim2d::Anim2DControllerAsset& asset,
    std::uint32_t clipIdx,
    std::string_view socketName,
    std::int32_t dir32) {
    std::vector<Anim2dResolvedSocketKeyRef> out;
    if (clipIdx >= asset.clips.size()) return out;
    const auto& clip = asset.clips[clipIdx];
    const float defaultDur = 1.0f / std::max(0.1f, clip.fps);

    auto frameStart = [&](std::int32_t fi) -> float {
        if (fi <= 0 || clip.frames.empty()) return 0.0f;
        float t = 0.0f;
        const std::size_t lim = std::min<std::size_t>(static_cast<std::size_t>(fi), clip.frames.size());
        for (std::size_t k = 0u; k < lim; ++k) {
            t += (clip.frames[k].durationSec > 0.0f) ? clip.frames[k].durationSec : defaultDur;
        }
        return t;
    };

    const std::uint32_t expectedDirs = aero_engine::anim2d::Anim2DControllerAsset::ExpectedDirSlotCount(clip.dirMode);
    std::uint32_t wantSlot = 0u;
    bool mirrorX = false;
    aero_engine::anim2d::Anim2DControllerAsset::MapDir32ToSlot(clip.dirMode, dir32, expectedDirs, wantSlot, mirrorX);

    std::map<std::int32_t, std::pair<int, Anim2dResolvedSocketKeyRef>> bestByFrame;
    for (std::uint32_t idx = 0u; idx < static_cast<std::uint32_t>(clip.sockets.size()); ++idx) {
        const auto& sk = clip.sockets[idx];
        if (sk.socketName != socketName) continue;
        int priority = 0;
        if (sk.dirIndex == static_cast<std::int32_t>(wantSlot)) priority = 2;
        else if (sk.dirIndex < 0) priority = 1;
        else continue;

        const std::int32_t keyFrame = sk.frameIndex;
        auto it = bestByFrame.find(keyFrame);
        if (it == bestByFrame.end() || priority >= it->second.first) {
            Anim2dResolvedSocketKeyRef ref{};
            ref.rawSocketIdx = idx;
            ref.frameIndex = keyFrame;
            ref.dirIndex = sk.dirIndex;
            ref.timeSec = frameStart(keyFrame);
            ref.scalarVal = sk.x;
            bestByFrame[keyFrame] = {priority, ref};
        }
    }
    for (const auto& kv : bestByFrame) {
        out.push_back(kv.second.second);
    }
    return out;
}
} // namespace

std::vector<MotionTrackView> MotionAuthoringController::Anim2dGetClipTracks(std::uint32_t clipIdx) const {
    std::vector<MotionTrackView> out;
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return out;
    const auto& clip = anim2dAsset_->clips[clipIdx];

    MotionTrackView bodyTrack{};
    bodyTrack.globalIndex = ((clipIdx & 0xFFFFu) << 16u) | 0u;
    bodyTrack.localIndex = 0u;
    bodyTrack.targetNodeIndex = 0u;
    bodyTrack.targetNodeName = anim2dAsset_->name.empty() ? "Body" : anim2dAsset_->name;
    bodyTrack.propTarget = static_cast<std::uint16_t>(aero::motion::MotionPropTarget::SlotAttachment);
    bodyTrack.propTargetName = "SpriteFrames";
    bodyTrack.valueKind = 2u;
    bodyTrack.keyframeCount = static_cast<std::uint32_t>(clip.frames.size());
    out.push_back(std::move(bodyTrack));

    for (std::uint32_t si = 0u; si < static_cast<std::uint32_t>(anim2dAsset_->defaultSockets.size()); ++si) {
        const auto& sk = anim2dAsset_->defaultSockets[si];
        const auto refs = CollectResolvedSocketKeysForTrack(*anim2dAsset_, clipIdx, sk.socketName, anim2dDir32_);
        const std::uint32_t localIdx = 1u + si;
        MotionTrackView tr{};
        tr.globalIndex = ((clipIdx & 0xFFFFu) << 16u) | (localIdx & 0xFFFFu);
        tr.localIndex = localIdx;
        tr.targetNodeIndex = 1u + si;
        tr.targetNodeName = sk.socketName;
        tr.propTarget = static_cast<std::uint16_t>(aero::motion::MotionPropTarget::X);
        tr.propTargetName = "SocketKey";
        tr.valueKind = 0u;
        tr.keyframeCount = static_cast<std::uint32_t>(refs.size());
        out.push_back(std::move(tr));
    }
    return out;
}

std::vector<MotionKeyframeView> MotionAuthoringController::Anim2dGetTrackKeyframes(std::uint32_t trackGlobalIdx) const {
    std::vector<MotionKeyframeView> out;
    if (!IsAnim2d() || !anim2dAsset_) return out;
    const std::uint32_t clipIdx = (trackGlobalIdx >> 16u) & 0xFFFFu;
    const std::uint32_t localTrackIdx = trackGlobalIdx & 0xFFFFu;
    if (clipIdx >= anim2dAsset_->clips.size()) return out;
    const auto& clip = anim2dAsset_->clips[clipIdx];

    if (localTrackIdx == 0u) {
        const float defaultDur = 1.0f / std::max(0.1f, clip.fps);
        float acc = 0.0f;
        out.reserve(clip.frames.size());
        for (std::uint32_t fi = 0u; fi < static_cast<std::uint32_t>(clip.frames.size()); ++fi) {
            MotionKeyframeView kv{};
            kv.globalIndex = ((clipIdx & 0xFFu) << 20u) | (fi & 0xFFFu);
            kv.localIndex = fi;
            kv.timeSec = acc;
            kv.scalarValue = static_cast<float>(fi);
            kv.rgbaOrU32 = fi;
            kv.interpKind = 1u; // Hold
            out.push_back(kv);
            acc += (clip.frames[fi].durationSec > 0.0f) ? clip.frames[fi].durationSec : defaultDur;
        }
        return out;
    }

    const std::uint32_t sockIdx = localTrackIdx - 1u;
    if (sockIdx >= anim2dAsset_->defaultSockets.size()) return out;
    const auto refs = CollectResolvedSocketKeysForTrack(
        *anim2dAsset_, clipIdx, anim2dAsset_->defaultSockets[sockIdx].socketName, anim2dDir32_);
    out.reserve(refs.size());
    for (std::uint32_t ki = 0u; ki < static_cast<std::uint32_t>(refs.size()); ++ki) {
        MotionKeyframeView kv{};
        kv.globalIndex = ((clipIdx & 0xFFu) << 20u) | ((localTrackIdx & 0xFFu) << 12u) | (ki & 0xFFFu);
        kv.localIndex = ki;
        kv.timeSec = refs[ki].timeSec;
        kv.scalarValue = refs[ki].scalarVal;
        kv.rgbaOrU32 = static_cast<std::uint32_t>(std::max<std::int32_t>(0, refs[ki].frameIndex));
        kv.interpKind = 1u;
        out.push_back(kv);
    }
    return out;
}

std::vector<MotionEventKeyView> MotionAuthoringController::Anim2dGetClipEventKeys(std::uint32_t clipIdx) const {
    std::vector<MotionEventKeyView> out;
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return out;
    const auto& evs = anim2dAsset_->clips[clipIdx].events;
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(evs.size()); ++i) {
        MotionEventKeyView v{};
        v.localIndex = i;
        v.timeSec = evs[i].timeSec;
        v.intArg = evs[i].intArg;
        v.floatArg = evs[i].floatArg;
        v.name = evs[i].name;
        v.stringArg = evs[i].stringArg;
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionInputView> MotionAuthoringController::Anim2dGetInputs() const {
    std::vector<MotionInputView> out;
    if (!IsAnim2d() || !anim2dAsset_) return out;
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(anim2dAsset_->params.size()); ++i) {
        const auto& p = anim2dAsset_->params[i];
        MotionInputView iv{};
        iv.index = i;
        iv.kind = static_cast<std::uint8_t>(p.kind);
        iv.defaultValue = p.defaultValue;
        iv.currentValue = (anim2dRuntime_ && anim2dInstance_.IsValid())
            ? anim2dRuntime_->GetParamValue(anim2dInstance_, p.name, p.defaultValue)
            : p.defaultValue;
        iv.name = p.name;
        out.push_back(std::move(iv));
    }
    return out;
}

std::vector<MotionColliderView> MotionAuthoringController::Anim2dGetColliders() const {
    std::vector<MotionColliderView> out;
    if (!IsAnim2d() || !anim2dAsset_) return out;
    const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);
    auto pushCol = [&](std::uint32_t idx, const aero_engine::anim2d::Anim2DColliderDef& c) {
        MotionColliderView v{};
        v.index = idx;
        v.boneNodeIndex = 0u;
        if (!c.socketName.empty()) {
            for (std::uint32_t si = 0u; si < static_cast<std::uint32_t>(anim2dAsset_->defaultSockets.size()); ++si) {
                if (anim2dAsset_->defaultSockets[si].socketName == c.socketName) {
                    v.boneNodeIndex = 1u + si;
                    break;
                }
            }
        }
        v.boneNodeName = c.socketName.empty() ? anim2dAsset_->name : c.socketName;
        v.shape = static_cast<std::uint8_t>(c.shape);
        v.role = static_cast<std::uint8_t>(c.role);
        v.layerMask = c.layerMask;
        v.offsetX = c.offsetX * ppu;
        v.offsetY = -c.offsetY * ppu;
        v.halfW = c.halfW * ppu;
        v.halfH = c.halfH * ppu;
        v.rotationRad = -c.rotationDeg * kDegToRad;
        v.name = c.name;
        out.push_back(std::move(v));
    };
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(anim2dAsset_->defaultColliders.size()); ++i) {
        pushCol(static_cast<std::uint32_t>(out.size()), anim2dAsset_->defaultColliders[i]);
    }
    for (const auto& clip : anim2dAsset_->clips) {
        for (const auto& col : clip.colliders) {
            pushCol(static_cast<std::uint32_t>(out.size()), col);
        }
    }
    return out;
}

std::vector<MotionWorldColliderView> MotionAuthoringController::Anim2dQueryWorldColliders() const {
    std::vector<MotionWorldColliderView> out;
    if (!IsAnim2d() || !anim2dAsset_ || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return out;
    const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);
    std::vector<aero_engine::anim2d::Anim2DWorldCollider> wcs;
    anim2dRuntime_->CollectWorldColliders(anim2dInstance_, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, wcs);
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(wcs.size()); ++i) {
        const auto& wc = wcs[i];
        MotionWorldColliderView v{};
        v.colliderIndex = i;
        v.shape = static_cast<std::uint8_t>(wc.shape);
        v.role = static_cast<std::uint8_t>(wc.role);
        v.layerMask = wc.layerMask;
        v.centerX = kAnim2dArtboardHalf + wc.centerX * ppu;
        v.centerY = kAnim2dArtboardHalf - wc.centerY * ppu;
        v.axisXX = std::cos(-wc.rotationRad);
        v.axisXY = std::sin(-wc.rotationRad);
        v.axisYX = -v.axisXY;
        v.axisYY = v.axisXX;
        v.halfW = wc.halfW * ppu;
        v.halfH = wc.halfH * ppu;
        const float ex = std::fabs(v.axisXX) * v.halfW + std::fabs(v.axisYX) * v.halfH;
        const float ey = std::fabs(v.axisXY) * v.halfW + std::fabs(v.axisYY) * v.halfH;
        v.aabbMinX = v.centerX - ex;
        v.aabbMinY = v.centerY - ey;
        v.aabbMaxX = v.centerX + ex;
        v.aabbMaxY = v.centerY + ey;
        v.name = wc.name;
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionLayerRuntimeView> MotionAuthoringController::Anim2dQueryLayerStates() const {
    std::vector<MotionLayerRuntimeView> out;
    if (!IsAnim2d() || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return out;
    const auto ls = anim2dRuntime_->QueryLayerStates(anim2dInstance_);
    for (const auto& s : ls) {
        MotionLayerRuntimeView v{};
        v.layerIndex = s.layerIndex;
        v.currentStateIndex = s.currentStateIndex;
        v.stateTimeSec = s.stateTimeSec;
        v.stateFinished = s.stateFinished;
        v.layerName = s.layerName;
        v.currentStateName = s.currentStateName;
        v.resolvedClipName = s.resolvedClipName;
        v.layerWeight = s.weight;
        v.enabled = s.enabled;
        if (anim2dAsset_ && s.layerIndex < anim2dAsset_->layers.size()) {
            v.blendMode = static_cast<std::uint8_t>(anim2dAsset_->layers[s.layerIndex].blendMode);
            v.partMask = anim2dAsset_->layers[s.layerIndex].partMask;
        }
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionStateView> MotionAuthoringController::Anim2dGetLayerStates(std::uint32_t layerIdx) const {
    std::vector<MotionStateView> out;
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return out;
    const auto& layer = anim2dAsset_->layers[layerIdx];
    for (std::uint32_t si = 0u; si < static_cast<std::uint32_t>(layer.states.size()); ++si) {
        const auto& st = layer.states[si];
        MotionStateView v{};
        v.localIndex = si;
        v.kind = static_cast<std::uint8_t>(st.kind);
        v.clipIndex = st.compiledClipIdx;
        v.name = st.name;
        if (st.kind == aero_engine::anim2d::Anim2DSmStateKind::BlendSpace2D) {
            v.kindLabel = "BlendSpace2D";
        } else if (st.kind == aero_engine::anim2d::Anim2DSmStateKind::Empty) {
            v.kindLabel = "Empty";
        } else if (st.kind == aero_engine::anim2d::Anim2DSmStateKind::AnyState) {
            v.kindLabel = "AnyState";
        } else {
            v.kindLabel = "Clip";
        }
        v.isEntry = (si == layer.compiledEntryStateIdx);
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionTransitionView> MotionAuthoringController::Anim2dGetLayerTransitions(std::uint32_t layerIdx) const {
    std::vector<MotionTransitionView> out;
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return out;
    const auto& layer = anim2dAsset_->layers[layerIdx];
    auto findStateIdx = [&](std::string_view n) -> std::uint32_t {
        if (n == "*" || n == "AnyState") return layer.compiledAnyStateIdx;
        for (std::uint32_t si = 0u; si < static_cast<std::uint32_t>(layer.states.size()); ++si) {
            if (layer.states[si].name == n) return si;
        }
        return MOTION_EDITOR_INVALID_INDEX;
    };
    for (std::uint32_t ti = 0u; ti < static_cast<std::uint32_t>(layer.transitions.size()); ++ti) {
        const auto& tr = layer.transitions[ti];
        MotionTransitionView tv{};
        tv.globalIndex = ti;
        tv.layerIndex = layerIdx;
        tv.fromStateIndex = findStateIdx(tr.fromState);
        tv.toStateIndex = tr.compiledToStateIdx;
        tv.durationSec = tr.durationSec;
        tv.exitTimeNormalized = tr.exitTimeNormalized;
        tv.hasExitTime = tr.hasExitTime;
        tv.canInterrupt = tr.canInterrupt;
        tv.conditionCount = static_cast<std::uint32_t>(tr.conditions.size());
        tv.fromStateName = tr.fromState;
        tv.toStateName = tr.toState;
        if (!tr.conditions.empty()) {
            const auto& c = tr.conditions[0];
            tv.label = (c.op == aero_engine::anim2d::Anim2DCondOp::TriggerFired)
                ? c.paramName
                : (c.paramName + " " + CondOpLabel2D(c.op));
        }
        out.push_back(std::move(tv));
    }
    return out;
}

std::vector<MotionConditionView> MotionAuthoringController::Anim2dGetTransitionConditions(std::uint32_t transitionGlobalIdx) const {
    std::vector<MotionConditionView> out;
    if (!IsAnim2d() || !anim2dAsset_ || activeLayerIdx_ >= anim2dAsset_->layers.size()) return out;
    const auto& layer = anim2dAsset_->layers[activeLayerIdx_];
    if (transitionGlobalIdx >= layer.transitions.size()) return out;
    const auto& tr = layer.transitions[transitionGlobalIdx];
    for (std::uint32_t ci = 0u; ci < static_cast<std::uint32_t>(tr.conditions.size()); ++ci) {
        const auto& c = tr.conditions[ci];
        MotionConditionView v{};
        v.globalIndex = ci;
        v.localIndex = ci;
        v.transitionGlobalIndex = transitionGlobalIdx;
        v.inputIndex = c.compiledParamIdx;
        v.op = static_cast<std::uint8_t>(c.op);
        v.threshold = c.threshold;
        v.inputName = c.paramName;
        v.opLabel = CondOpLabel2D(c.op);
        out.push_back(std::move(v));
    }
    return out;
}

MotionGraphProjection MotionAuthoringController::Anim2dBuildStateMachineGraphView(std::uint32_t layerIdx) const {
    MotionGraphProjection proj{};
    proj.layerIndex = layerIdx;
    if (!IsAnim2d() || !anim2dAsset_ || anim2dAsset_->layers.empty()) return proj;
    if (layerIdx >= anim2dAsset_->layers.size()) {
        layerIdx = 0u;
        proj.layerIndex = 0u;
    }
    proj.stateMachineName = anim2dAsset_->name;
    const auto& layer = anim2dAsset_->layers[layerIdx];
    proj.layerName = layer.name;

    std::uint32_t activeStateIdx = MOTION_EDITOR_INVALID_INDEX;
    for (const auto& ls : Anim2dQueryLayerStates()) {
        if (ls.layerIndex == layerIdx) {
            activeStateIdx = ls.currentStateIndex;
            break;
        }
    }

    for (std::uint32_t si = 0u; si < static_cast<std::uint32_t>(layer.states.size()); ++si) {
        const auto& st = layer.states[si];
        VisualGraphViewNode vn{};
        vn.id = "sm_l" + std::to_string(layerIdx) + "_s" + std::to_string(si);
        vn.title = st.name;
        if (st.kind == aero_engine::anim2d::Anim2DSmStateKind::AnyState) {
            vn.category = "AnyState";
        } else if (st.kind == aero_engine::anim2d::Anim2DSmStateKind::Entry) {
            vn.category = "Entry";
        } else if (st.kind == aero_engine::anim2d::Anim2DSmStateKind::Exit) {
            vn.category = "Exit";
        } else if (st.kind == aero_engine::anim2d::Anim2DSmStateKind::BlendSpace2D) {
            vn.category = "BlendSpace2D";
        } else if (st.kind == aero_engine::anim2d::Anim2DSmStateKind::Empty) {
            vn.category = "Empty";
        } else {
            vn.category = "Clip";
        }
        const std::uint64_t posKey = (static_cast<std::uint64_t>(layerIdx) << 32u) | static_cast<std::uint64_t>(si);
        if (const auto it = stateGraphNodePositions_.find(posKey); it != stateGraphNodePositions_.end()) {
            vn.x = it->second.first;
            vn.y = it->second.second;
        } else {
            vn.x = st.editorX;
            vn.y = st.editorY;
        }
        vn.inputs = {"In"};
        vn.outputs = {"Out"};
        vn.isInitial = (si == layer.compiledEntryStateIdx);
        vn.isActiveRuntime = (si == activeStateIdx);
        proj.nodes.push_back(std::move(vn));
    }

    for (const auto& tr : layer.transitions) {
        std::uint32_t fromIdx = MOTION_EDITOR_INVALID_INDEX;
        if (tr.fromState == "*" || tr.fromState == "AnyState") {
            fromIdx = layer.compiledAnyStateIdx;
        } else {
            for (std::uint32_t si = 0u; si < static_cast<std::uint32_t>(layer.states.size()); ++si) {
                if (layer.states[si].name == tr.fromState) {
                    fromIdx = si;
                    break;
                }
            }
        }
        if (fromIdx == MOTION_EDITOR_INVALID_INDEX || tr.compiledToStateIdx >= layer.states.size()) continue;
        VisualGraphViewLink vl{};
        vl.fromNodeId = "sm_l" + std::to_string(layerIdx) + "_s" + std::to_string(fromIdx);
        vl.fromPin = "Out";
        vl.toNodeId = "sm_l" + std::to_string(layerIdx) + "_s" + std::to_string(tr.compiledToStateIdx);
        vl.toPin = "In";
        if (!tr.conditions.empty()) {
            const auto& c = tr.conditions[0];
            if (c.op == aero_engine::anim2d::Anim2DCondOp::TriggerFired) {
                vl.label = c.paramName;
            } else {
                char buf[64]{};
                std::snprintf(buf, sizeof(buf), "%s %s %.1f", c.paramName.c_str(), CondOpLabel2D(c.op), c.threshold);
                vl.label = buf;
            }
        } else if (tr.hasExitTime) {
            vl.label = "OnExit";
        }
        proj.links.push_back(std::move(vl));
    }
    return proj;
}

bool MotionAuthoringController::Anim2dGetArtboardSize(float& outWidth, float& outHeight) const {
    outWidth = kAnim2dArtboardSize;
    outHeight = kAnim2dArtboardSize;
    return IsAnim2d();
}

bool MotionAuthoringController::Anim2dComputeNodeWorldMatrices(std::vector<aero::motion::MotionMat2D>& outWorldMats) const {
    outWorldMats.clear();
    const auto eval = Anim2dGetEvaluatedNodes();
    outWorldMats.reserve(eval.size());
    for (const auto& p : eval) {
        const float cs = std::cos(p.rotation_rad);
        const float sn = std::sin(p.rotation_rad);
        aero::motion::MotionMat2D m{};
        m.m00 = cs * p.scale_x;
        m.m01 = -sn * p.scale_y;
        m.m10 = sn * p.scale_x;
        m.m11 = cs * p.scale_y;
        m.tx = p.x;
        m.ty = p.y;
        outWorldMats.push_back(m);
    }
    return true;
}

bool MotionAuthoringController::Anim2dAddNode(std::string_view name, float x, float y, std::uint32_t* outNodeLocalIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    if (!anim2dAsset_->parts.empty()) {
        std::string parentName;
        if (selectedNodeIdx_ < anim2dAsset_->parts.size()) {
            parentName = anim2dAsset_->parts[selectedNodeIdx_].name;
        } else {
            parentName = anim2dAsset_->parts[0].name;
        }
        const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);
        const float lx = (x - kAnim2dArtboardHalf) / ppu;
        const float ly = (kAnim2dArtboardHalf - y) / ppu;
        return AddPartAnim2D(
            name.empty() ? ("socket_" + std::to_string(anim2dAsset_->parts.size())) : name,
            parentName,
            static_cast<std::uint8_t>(aero_engine::anim2d::Anim2DPartKind::Socket),
            {},
            lx,
            ly,
            outNodeLocalIdx);
    }
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    const float ppu = std::max(1.0f, next.pixelsPerUnit);
    aero_engine::anim2d::Anim2DSocketKey sk{};
    sk.socketName = name.empty() ? ("socket_" + std::to_string(next.defaultSockets.size())) : std::string(name);
    if (sk.socketName == "Bone") {
        sk.socketName = "socket_" + std::to_string(next.defaultSockets.size());
    }
    sk.x = (x - kAnim2dArtboardHalf) / ppu;
    sk.y = (kAnim2dArtboardHalf - y) / ppu;
    const std::uint32_t nodeIdx = 1u + static_cast<std::uint32_t>(next.defaultSockets.size());
    next.defaultSockets.push_back(sk);
    if (outNodeLocalIdx) *outNodeLocalIdx = nodeIdx;
    selectedNodeIdx_ = nodeIdx;
    return Anim2dCommitAsset("Add 2D Socket " + sk.socketName, std::move(next), before);
}

bool MotionAuthoringController::Anim2dRemoveNode(std::uint32_t nodeLocalIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    if (!anim2dAsset_->parts.empty()) {
        return RemovePartAnim2D(nodeLocalIdx);
    }
    if (nodeLocalIdx == 0u) return false;
    const std::uint32_t sockIdx = nodeLocalIdx - 1u;
    if (sockIdx >= anim2dAsset_->defaultSockets.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    const std::string deadName = next.defaultSockets[sockIdx].socketName;
    next.defaultSockets.erase(next.defaultSockets.begin() + static_cast<std::ptrdiff_t>(sockIdx));
    for (auto& clip : next.clips) {
        clip.sockets.erase(
            std::remove_if(clip.sockets.begin(), clip.sockets.end(), [&](const auto& csk) {
                return csk.socketName == deadName;
            }),
            clip.sockets.end());
    }
    selectedNodeIdx_ = 0u;
    ClampSelectionAndIndices();
    return Anim2dCommitAsset("Remove 2D Socket", std::move(next), before);
}

bool MotionAuthoringController::Anim2dRenameNode(std::uint32_t nodeLocalIdx, std::string_view newName) {
    if (!IsAnim2d() || !anim2dAsset_ || newName.empty()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    if (!next.parts.empty()) {
        if (nodeLocalIdx >= next.parts.size()) return false;
        const std::string oldName = next.parts[nodeLocalIdx].name;
        if (newName == oldName) return true;
        if (next.FindPartIndex(newName) < next.parts.size()) return false;
        const std::string nextName = std::string(newName);
        next.parts[nodeLocalIdx].name = nextName;
        for (auto& pt : next.parts) {
            if (pt.parentName == oldName) pt.parentName = nextName;
        }
        for (auto& clip : next.clips) {
            for (auto& tr : clip.partTracks) {
                if (tr.partName == oldName) tr.partName = nextName;
            }
        }
        for (auto& lay : next.layers) {
            for (auto& pm : lay.partMask) {
                if (pm == oldName) pm = nextName;
            }
        }
        return Anim2dCommitAsset("Rename 2D Part", std::move(next), before);
    }
    if (nodeLocalIdx == 0u) {
        next.name = std::string(newName);
        return Anim2dCommitAsset("Rename 2D Actor", std::move(next), before);
    }
    const std::uint32_t sockIdx = nodeLocalIdx - 1u;
    if (sockIdx >= next.defaultSockets.size()) return false;
    const std::string oldName = next.defaultSockets[sockIdx].socketName;
    next.defaultSockets[sockIdx].socketName = std::string(newName);
    for (auto& clip : next.clips) {
        for (auto& sk : clip.sockets) {
            if (sk.socketName == oldName) sk.socketName = std::string(newName);
        }
    }
    return Anim2dCommitAsset("Rename 2D Socket", std::move(next), before);
}

bool MotionAuthoringController::Anim2dReparentNode(std::uint32_t nodeLocalIdx, std::uint32_t newParentLocalIdx) {
    if (!anim2dAsset_ || nodeLocalIdx == 0u) return false;
    const auto& parts = anim2dAsset_->parts;
    if (nodeLocalIdx >= parts.size() || newParentLocalIdx >= parts.size()) return false;
    std::uint32_t ancestor = newParentLocalIdx;
    std::size_t remaining = parts.size();
    while (ancestor < parts.size()) {
        if (ancestor == nodeLocalIdx || remaining == 0u) return false;
        --remaining;
        const auto parent = parts[ancestor].compiledParentIdx;
        if (parent == ancestor && ancestor == 0u) break;
        ancestor = parent;
    }
    const auto& parentName = parts[newParentLocalIdx].name;
    if (parts[nodeLocalIdx].parentName == parentName) return true;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.parts[nodeLocalIdx].parentName = parentName;
    return Anim2dCommitAsset("Reparent 2D Node", std::move(next), before);
}

bool MotionAuthoringController::Anim2dPatchNodeRestTransform(
    std::uint32_t nodeLocalIdx,
    float x,
    float y,
    float rotationRad,
    float scaleX,
    float scaleY,
    bool hidden,
    std::string mergeKey) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    if (!anim2dAsset_->parts.empty()) {
        if (nodeLocalIdx >= anim2dAsset_->parts.size()) return false;
        const std::string before = anim2dAsset_->SerializeToText();
        auto next = *anim2dAsset_;
        const float ppu = std::max(1.0f, next.pixelsPerUnit);
        auto& pt = next.parts[nodeLocalIdx];
        const auto* pose = GetAnim2DEvaluatedPose();
        float parentWorldX = 0.0f;
        float parentWorldY = 0.0f;
        float parentWorldRot = 0.0f;
        if (pose && pt.compiledParentIdx < pose->parts.size()) {
            parentWorldX = pose->parts[pt.compiledParentIdx].worldX;
            parentWorldY = pose->parts[pt.compiledParentIdx].worldY;
            parentWorldRot = pose->parts[pt.compiledParentIdx].worldRotationDeg;
        }
        const float absLocalX = (x - kAnim2dArtboardHalf) / ppu - parentWorldX;
        const float absLocalY = (kAnim2dArtboardHalf - y) / ppu - parentWorldY;
        const float absRotDeg = -rotationRad * kRadToDeg - parentWorldRot;
        pt.x = absLocalX;
        pt.y = absLocalY;
        pt.rotationDeg = absRotDeg;
        pt.scaleX = scaleX;
        pt.scaleY = scaleY;
        pt.visible = !hidden;
        std::string desc = "Edit 2D Part " + pt.name;
        return Anim2dCommitAsset(std::move(desc), std::move(next), before, std::move(mergeKey));
    }
    if (nodeLocalIdx == 0u) return false;
    const std::uint32_t sockIdx = nodeLocalIdx - 1u;
    if (sockIdx >= anim2dAsset_->defaultSockets.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    const float ppu = std::max(1.0f, next.pixelsPerUnit);
    const auto* pose = GetAnim2DEvaluatedPose();
    const bool mirrorX = (pose != nullptr) && pose->mirrorX;
    auto& defSk = next.defaultSockets[sockIdx];
    const float rawLocalX = (x - kAnim2dArtboardHalf) / ppu;
    const float rawLocalY = (kAnim2dArtboardHalf - y) / ppu;
    const float rawRotDeg = -rotationRad * kRadToDeg;
    const float unflippedX = (mirrorX && defSk.inheritFlipX) ? -rawLocalX : rawLocalX;
    const float unflippedRot = (mirrorX && defSk.inheritFlipX) ? -rawRotDeg : rawRotDeg;

    if (autoKeyEnabled_ && activeClipIdx_ < next.clips.size()) {
        const std::uint32_t frameIdx = Anim2dFrameIndexAtTime(activeClipIdx_, currentTimeSec_);
        const std::uint32_t dirSlot = Anim2dCurrentDirSlot(activeClipIdx_, frameIdx);
        auto& clipSockets = next.clips[activeClipIdx_].sockets;
        aero_engine::anim2d::Anim2DSocketKey* target = nullptr;
        for (auto& csk : clipSockets) {
            if (csk.socketName == defSk.socketName &&
                csk.frameIndex == static_cast<std::int32_t>(frameIdx) &&
                csk.dirIndex == static_cast<std::int32_t>(dirSlot)) {
                target = &csk;
                break;
            }
        }
        if (!target) {
            clipSockets.push_back(defSk);
            target = &clipSockets.back();
            target->frameIndex = static_cast<std::int32_t>(frameIdx);
            target->dirIndex = static_cast<std::int32_t>(dirSlot);
        }
        target->x = unflippedX;
        target->y = rawLocalY;
        target->rotationDeg = unflippedRot;
        target->scaleX = scaleX;
        target->scaleY = scaleY;
        target->visible = !hidden;
        return Anim2dCommitAsset("Key 2D Socket", std::move(next), before, std::move(mergeKey));
    }

    defSk.x = unflippedX;
    defSk.y = rawLocalY;
    defSk.rotationDeg = unflippedRot;
    defSk.scaleX = scaleX;
    defSk.scaleY = scaleY;
    defSk.visible = !hidden;
    return Anim2dCommitAsset("Edit 2D Socket", std::move(next), before, std::move(mergeKey));
}

bool MotionAuthoringController::Anim2dAddClip(std::string_view name, float /*durationSec*/, std::uint8_t loopMode, std::uint32_t* outClipIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    aero_engine::anim2d::Anim2DClipDef c{};
    c.name = name.empty() ? ("Clip_" + std::to_string(next.clips.size())) : std::string(name);
    c.materialName = next.defaultMaterial;
    c.loopMode = static_cast<aero_engine::anim2d::Anim2DLoopMode>(std::min<std::uint8_t>(loopMode, 2u));
    c.fps = next.defaultFps;
    aero_engine::anim2d::Anim2DFrameDef fr{};
    fr.dirs.push_back(aero_engine::anim2d::Anim2DSpriteSample{c.materialName, "", false, false, 0.5f, 0.5f, 0.0f, 0.0f});
    c.frames.push_back(std::move(fr));
    const std::uint32_t idx = static_cast<std::uint32_t>(next.clips.size());
    next.clips.push_back(std::move(c));
    activeClipIdx_ = idx;
    if (outClipIdx) *outClipIdx = idx;
    return Anim2dCommitAsset("Add 2D Clip", std::move(next), before);
}

bool MotionAuthoringController::Anim2dRemoveClip(std::uint32_t clipIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.clips.erase(next.clips.begin() + static_cast<std::ptrdiff_t>(clipIdx));
    if (activeClipIdx_ >= next.clips.size()) activeClipIdx_ = 0u;
    return Anim2dCommitAsset("Remove 2D Clip", std::move(next), before);
}

bool MotionAuthoringController::Anim2dPatchClip(
    std::uint32_t clipIdx,
    std::string_view name,
    float /*durationSec*/,
    float fps,
    std::uint8_t loopMode,
    std::string_view groupName,
    std::string mergeKey) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& c = next.clips[clipIdx];
    const std::string oldName = c.name;
    if (!name.empty()) c.name = std::string(name);
    c.fps = std::max(0.1f, fps);
    c.loopMode = static_cast<aero_engine::anim2d::Anim2DLoopMode>(std::min<std::uint8_t>(loopMode, 2u));
    c.groupName = std::string(groupName);
    for (auto& lay : next.layers) {
        for (auto& st : lay.states) {
            if (st.clipName == oldName) st.clipName = c.name;
        }
    }
    return Anim2dCommitAsset("Edit 2D Clip", std::move(next), before, std::move(mergeKey));
}

bool MotionAuthoringController::Anim2dAddEventKey(std::uint32_t clipIdx, const motion_editor_event_key_t& ev) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    aero_engine::anim2d::Anim2DEventKey ek{};
    ek.name = ev.name;
    ek.timeSec = std::max(0.0f, ev.time_sec);
    ek.intArg = ev.int_arg;
    ek.floatArg = ev.float_arg;
    ek.stringArg = ev.string_arg;
    next.clips[clipIdx].events.push_back(std::move(ek));
    return Anim2dCommitAsset("Add 2D Anim Event", std::move(next), before);
}

bool MotionAuthoringController::Anim2dPatchEventKey(std::uint32_t clipIdx, std::uint32_t eventLocalIdx, const motion_editor_event_key_t& ev) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (eventLocalIdx >= anim2dAsset_->clips[clipIdx].events.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& ek = next.clips[clipIdx].events[eventLocalIdx];
    if (ev.name[0]) ek.name = ev.name;
    ek.timeSec = std::max(0.0f, ev.time_sec);
    ek.intArg = ev.int_arg;
    ek.floatArg = ev.float_arg;
    ek.stringArg = ev.string_arg;
    return Anim2dCommitAsset("Edit 2D Anim Event", std::move(next), before);
}

bool MotionAuthoringController::Anim2dRemoveEventKey(std::uint32_t clipIdx, std::uint32_t eventLocalIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto& evs = anim2dAsset_->clips[clipIdx].events;
    if (eventLocalIdx >= evs.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.clips[clipIdx].events.erase(next.clips[clipIdx].events.begin() + static_cast<std::ptrdiff_t>(eventLocalIdx));
    return Anim2dCommitAsset("Remove 2D Anim Event", std::move(next), before);
}

bool MotionAuthoringController::Anim2dAddCollider(const motion_editor_collider_t& col, std::uint32_t* outColliderIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    const float ppu = std::max(1.0f, next.pixelsPerUnit);
    aero_engine::anim2d::Anim2DColliderDef c{};
    c.name = col.name[0] ? col.name : "Hitbox";
    c.shape = static_cast<aero_engine::anim2d::Anim2DColliderShape>(std::min<std::uint8_t>(col.shape, 2u));
    c.role = static_cast<aero_engine::anim2d::Anim2DColliderRole>(std::min<std::uint8_t>(col.role, 2u));
    c.layerMask = col.layer_mask;
    c.offsetX = col.offset_x / ppu;
    c.offsetY = -col.offset_y / ppu;
    c.halfW = std::max(0.02f, col.half_w / ppu);
    c.halfH = std::max(0.02f, col.half_h / ppu);
    c.rotationDeg = -col.rotation_rad * kRadToDeg;
    auto& list = next.clips[activeClipIdx_].colliders;
    const std::uint32_t idx = static_cast<std::uint32_t>(list.size());
    list.push_back(std::move(c));
    if (outColliderIdx) *outColliderIdx = idx;
    return Anim2dCommitAsset("Add 2D Collider", std::move(next), before);
}

bool MotionAuthoringController::Anim2dRemoveCollider(std::uint32_t colliderIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    if (colliderIdx >= anim2dAsset_->clips[activeClipIdx_].colliders.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.clips[activeClipIdx_].colliders.erase(
        next.clips[activeClipIdx_].colliders.begin() + static_cast<std::ptrdiff_t>(colliderIdx));
    return Anim2dCommitAsset("Remove 2D Collider", std::move(next), before);
}

bool MotionAuthoringController::Anim2dPatchCollider(std::uint32_t colliderIdx, const motion_editor_collider_t& col, std::string mergeKey) {
    if (!IsAnim2d() || !anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    if (colliderIdx >= anim2dAsset_->clips[activeClipIdx_].colliders.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    const float ppu = std::max(1.0f, next.pixelsPerUnit);
    auto& c = next.clips[activeClipIdx_].colliders[colliderIdx];
    if (col.name[0]) c.name = col.name;
    c.shape = static_cast<aero_engine::anim2d::Anim2DColliderShape>(std::min<std::uint8_t>(col.shape, 2u));
    c.role = static_cast<aero_engine::anim2d::Anim2DColliderRole>(std::min<std::uint8_t>(col.role, 2u));
    c.layerMask = col.layer_mask;
    c.offsetX = col.offset_x / ppu;
    c.offsetY = -col.offset_y / ppu;
    c.halfW = std::max(0.02f, col.half_w / ppu);
    c.halfH = std::max(0.02f, col.half_h / ppu);
    c.rotationDeg = -col.rotation_rad * kRadToDeg;
    return Anim2dCommitAsset("Edit 2D Collider", std::move(next), before, std::move(mergeKey));
}

bool MotionAuthoringController::Anim2dAddStateMachine(std::string_view name, std::uint32_t* outSmIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    if (next.layers.empty()) {
        aero_engine::anim2d::Anim2DSmLayerDef lay{};
        lay.name = name.empty() ? "Base" : std::string(name);
        if (!next.clips.empty()) {
            lay.entryState = next.clips[0].name;
            lay.states.push_back({next.clips[0].name, next.clips[0].groupName, aero_engine::anim2d::Anim2DSmStateKind::Clip, next.clips[0].name, 180.0f, 120.0f});
        }
        next.layers.push_back(std::move(lay));
    }
    if (outSmIdx) *outSmIdx = 0u;
    return Anim2dCommitAsset("Ensure State Machine", std::move(next), before);
}

bool MotionAuthoringController::Anim2dAddState(
    std::uint32_t layerIdx,
    std::string_view name,
    std::uint32_t clipIdx,
    std::uint8_t kind,
    std::uint32_t* outStateLocalIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    if (next.layers.empty()) next.layers.push_back(aero_engine::anim2d::Anim2DSmLayerDef{});
    if (layerIdx >= next.layers.size()) return false;
    auto& lay = next.layers[layerIdx];
    aero_engine::anim2d::Anim2DSmStateDef st{};
    st.name = name.empty() ? ("State_" + std::to_string(lay.states.size())) : std::string(name);
    st.kind = static_cast<aero_engine::anim2d::Anim2DSmStateKind>(std::min<std::uint8_t>(kind, 5u));
    if (st.kind == aero_engine::anim2d::Anim2DSmStateKind::Clip) {
        if (clipIdx < next.clips.size()) {
            st.clipName = next.clips[clipIdx].name;
        } else if (!next.clips.empty()) {
            st.clipName = next.clips[0].name;
        }
    }
    const std::size_t col = lay.states.size() % 3u;
    const std::size_t row = lay.states.size() / 3u;
    st.editorX = 80.0f + static_cast<float>(col) * 220.0f;
    st.editorY = 80.0f + static_cast<float>(row) * 130.0f;
    const std::uint32_t idx = static_cast<std::uint32_t>(lay.states.size());
    lay.states.push_back(std::move(st));
    selectedStateIdx_ = idx;
    if (outStateLocalIdx) *outStateLocalIdx = idx;
    return Anim2dCommitAsset("Add 2D State", std::move(next), before);
}

bool MotionAuthoringController::Anim2dPatchState(
    std::uint32_t layerIdx,
    std::uint32_t stateLocalIdx,
    std::string_view name,
    std::uint32_t clipIdx,
    std::uint8_t kind,
    bool makeEntry,
    std::string mergeKey) {
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateLocalIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& lay = next.layers[layerIdx];
    auto& st = lay.states[stateLocalIdx];
    const std::string oldName = st.name;
    if (!name.empty()) st.name = std::string(name);
    st.kind = static_cast<aero_engine::anim2d::Anim2DSmStateKind>(std::min<std::uint8_t>(kind, 5u));
    if (clipIdx < next.clips.size()) st.clipName = next.clips[clipIdx].name;
    if (makeEntry || lay.entryState == oldName) lay.entryState = st.name;
    for (auto& tr : lay.transitions) {
        if (tr.fromState == oldName) tr.fromState = st.name;
        if (tr.toState == oldName) tr.toState = st.name;
    }
    return Anim2dCommitAsset("Edit 2D State", std::move(next), before, std::move(mergeKey));
}

bool MotionAuthoringController::Anim2dRemoveState(std::uint32_t layerIdx, std::uint32_t stateLocalIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateLocalIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& lay = next.layers[layerIdx];
    const std::string dead = lay.states[stateLocalIdx].name;
    lay.states.erase(lay.states.begin() + static_cast<std::ptrdiff_t>(stateLocalIdx));
    lay.transitions.erase(
        std::remove_if(lay.transitions.begin(), lay.transitions.end(), [&dead](const auto& tr) {
            return tr.fromState == dead || tr.toState == dead;
        }),
        lay.transitions.end());
    selectedStateIdx_ = MOTION_EDITOR_INVALID_INDEX;
    return Anim2dCommitAsset("Remove 2D State", std::move(next), before);
}

bool MotionAuthoringController::Anim2dAddStateTransition(
    std::uint32_t layerIdx,
    std::uint32_t fromStateIdx,
    std::uint32_t toStateIdx,
    float durationSec,
    std::uint32_t* outGlobalIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    const auto& sts = anim2dAsset_->layers[layerIdx].states;
    if (fromStateIdx >= sts.size() || toStateIdx >= sts.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    aero_engine::anim2d::Anim2DSmTransitionDef tr{};
    tr.fromState = sts[fromStateIdx].name;
    tr.toState = sts[toStateIdx].name;
    tr.durationSec = std::max(0.0f, durationSec);
    auto& trs = next.layers[layerIdx].transitions;
    const std::uint32_t idx = static_cast<std::uint32_t>(trs.size());
    trs.push_back(std::move(tr));
    if (outGlobalIdx) *outGlobalIdx = idx;
    return Anim2dCommitAsset("Add 2D Transition", std::move(next), before);
}

bool MotionAuthoringController::Anim2dRemoveStateTransition(std::uint32_t transitionGlobalIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || activeLayerIdx_ >= anim2dAsset_->layers.size()) return false;
    auto& trs = anim2dAsset_->layers[activeLayerIdx_].transitions;
    if (transitionGlobalIdx >= trs.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.layers[activeLayerIdx_].transitions.erase(
        next.layers[activeLayerIdx_].transitions.begin() + static_cast<std::ptrdiff_t>(transitionGlobalIdx));
    return Anim2dCommitAsset("Remove 2D Transition", std::move(next), before);
}

bool MotionAuthoringController::Anim2dPatchTransition(
    std::uint32_t transitionGlobalIdx,
    const motion_editor_transition_patch_t& patch,
    std::string mergeKey) {
    if (!IsAnim2d() || !anim2dAsset_ || activeLayerIdx_ >= anim2dAsset_->layers.size()) return false;
    if (transitionGlobalIdx >= anim2dAsset_->layers[activeLayerIdx_].transitions.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& tr = next.layers[activeLayerIdx_].transitions[transitionGlobalIdx];
    tr.durationSec = std::max(0.0f, patch.duration_sec);
    tr.hasExitTime = ((patch.flags & 1u) != 0u);
    tr.exitTimeNormalized = std::clamp(patch.exit_time, 0.0f, 1.0f);
    tr.canInterrupt = ((patch.flags & 4u) != 0u);
    return Anim2dCommitAsset("Edit 2D Transition", std::move(next), before, std::move(mergeKey));
}

bool MotionAuthoringController::Anim2dAddInput(std::string_view name, std::uint8_t kind, float defaultValue, std::uint32_t* outInputIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    aero_engine::anim2d::Anim2DSmParamDef p{};
    p.name = name.empty() ? ("Param_" + std::to_string(next.params.size())) : std::string(name);
    p.kind = static_cast<aero_engine::anim2d::Anim2DParamKind>(std::min<std::uint8_t>(kind, 3u));
    p.defaultValue = defaultValue;
    const std::uint32_t idx = static_cast<std::uint32_t>(next.params.size());
    next.params.push_back(std::move(p));
    if (outInputIdx) *outInputIdx = idx;
    return Anim2dCommitAsset("Add 2D Parameter", std::move(next), before);
}

bool MotionAuthoringController::Anim2dRemoveInput(std::uint32_t inputIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || inputIdx >= anim2dAsset_->params.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.params.erase(next.params.begin() + static_cast<std::ptrdiff_t>(inputIdx));
    return Anim2dCommitAsset("Remove 2D Parameter", std::move(next), before);
}

bool MotionAuthoringController::Anim2dAddTransitionCondition(
    std::uint32_t transitionGlobalIdx,
    std::uint32_t inputIdx,
    std::uint8_t op,
    float threshold) {
    if (!IsAnim2d() || !anim2dAsset_ || activeLayerIdx_ >= anim2dAsset_->layers.size()) return false;
    if (transitionGlobalIdx >= anim2dAsset_->layers[activeLayerIdx_].transitions.size()) return false;
    if (inputIdx >= anim2dAsset_->params.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    aero_engine::anim2d::Anim2DSmCondDef c{};
    c.paramName = next.params[inputIdx].name;
    c.op = static_cast<aero_engine::anim2d::Anim2DCondOp>(std::min<std::uint8_t>(op, 6u));
    c.threshold = threshold;
    next.layers[activeLayerIdx_].transitions[transitionGlobalIdx].conditions.push_back(std::move(c));
    return Anim2dCommitAsset("Add 2D Transition Condition", std::move(next), before);
}

bool MotionAuthoringController::Anim2dRemoveTransitionCondition(std::uint32_t transitionGlobalIdx, std::uint32_t condLocalIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || activeLayerIdx_ >= anim2dAsset_->layers.size()) return false;
    if (transitionGlobalIdx >= anim2dAsset_->layers[activeLayerIdx_].transitions.size()) return false;
    auto& cs = anim2dAsset_->layers[activeLayerIdx_].transitions[transitionGlobalIdx].conditions;
    if (condLocalIdx >= cs.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& ncs = next.layers[activeLayerIdx_].transitions[transitionGlobalIdx].conditions;
    ncs.erase(ncs.begin() + static_cast<std::ptrdiff_t>(condLocalIdx));
    return Anim2dCommitAsset("Remove 2D Transition Condition", std::move(next), before);
}

bool MotionAuthoringController::Anim2dPatchTransitionCondition(
    std::uint32_t /*condGlobalIdx*/,
    std::uint32_t inputIdx,
    std::uint8_t op,
    float threshold,
    std::string mergeKey) {
    if (!IsAnim2d() || !anim2dAsset_ || inputIdx >= anim2dAsset_->params.size()) return false;
    (void)op;
    (void)threshold;
    (void)mergeKey;
    return false;
}

// ============================================================================
// Public .anim2d Specialized Authoring APIs
// ============================================================================

bool MotionAuthoringController::PatchActorPropsAnim2D(
    std::string_view name,
    std::string_view defaultState,
    std::string_view defaultMaterial,
    float pixelsPerUnit,
    float defaultFps,
    bool ySortDefault) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    if (!name.empty()) next.name = std::string(name);
    if (!defaultState.empty()) next.defaultState = std::string(defaultState);
    if (!defaultMaterial.empty()) next.defaultMaterial = std::string(defaultMaterial);
    next.pixelsPerUnit = std::max(1.0f, pixelsPerUnit);
    next.defaultFps = std::max(0.1f, defaultFps);
    next.ySortDefault = ySortDefault;
    return Anim2dCommitAsset("Edit Actor2D Settings", std::move(next), before);
}

bool MotionAuthoringController::AddOrPatchMaterialAnim2D(
    std::string_view name,
    std::string_view baseColorPath,
    std::string_view normalMapPath,
    std::string_view emissiveMapPath,
    std::string_view maskMapPath,
    bool packedSpriteMaps,
    bool lit2D,
    bool useMaskTint,
    std::uint8_t blendMode) {
    if (!IsAnim2d() || !anim2dAsset_ || name.empty()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    aero_engine::anim2d::Anim2DMaterialDef* target = nullptr;
    for (auto& m : next.materials) {
        if (m.name == name) {
            target = &m;
            break;
        }
    }
    if (!target) {
        next.materials.emplace_back();
        target = &next.materials.back();
        target->name = std::string(name);
    }
    target->baseColorPath = std::string(baseColorPath);
    target->normalMapPath = std::string(normalMapPath);
    target->emissiveMapPath = std::string(emissiveMapPath);
    target->maskMapPath = std::string(maskMapPath);
    target->packedSpriteMaps = packedSpriteMaps;
    target->lit2D = lit2D;
    target->useMaskTint = useMaskTint;
    target->blendMode = static_cast<aero_engine::anim2d::Anim2DBlendMode>(std::min<std::uint8_t>(blendMode, 2u));
    if (next.defaultMaterial.empty()) next.defaultMaterial = target->name;
    return Anim2dCommitAsset("Edit 2D Material " + target->name, std::move(next), before);
}

bool MotionAuthoringController::RemoveMaterialAnim2D(std::uint32_t matIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || matIdx >= anim2dAsset_->materials.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.materials.erase(next.materials.begin() + static_cast<std::ptrdiff_t>(matIdx));
    return Anim2dCommitAsset("Remove 2D Material", std::move(next), before);
}

bool MotionAuthoringController::PatchClipAnim2D(
    std::uint32_t clipIdx,
    std::string_view name,
    std::string_view groupName,
    std::string_view materialName,
    std::uint8_t dirMode,
    std::uint8_t loopMode,
    float fps) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& c = next.clips[clipIdx];
    const std::string oldName = c.name;
    if (!name.empty()) c.name = std::string(name);
    c.groupName = std::string(groupName);
    c.materialName = std::string(materialName);
    c.dirMode = static_cast<aero_engine::anim2d::Anim2DDirectionMode>(std::min<std::uint8_t>(dirMode, 5u));
    c.loopMode = static_cast<aero_engine::anim2d::Anim2DLoopMode>(std::min<std::uint8_t>(loopMode, 2u));
    c.fps = std::max(0.1f, fps);
    for (auto& lay : next.layers) {
        for (auto& st : lay.states) {
            if (st.clipName == oldName) st.clipName = c.name;
        }
    }
    return Anim2dCommitAsset("Update 2D Clip " + c.name, std::move(next), before);
}

bool MotionAuthoringController::SetFrameDurationAnim2D(std::uint32_t clipIdx, std::uint32_t frameIdx, float durationSec) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (frameIdx >= anim2dAsset_->clips[clipIdx].frames.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.clips[clipIdx].frames[frameIdx].durationSec = std::max(0.0f, durationSec);
    return Anim2dCommitAsset("Set Frame Duration", std::move(next), before);
}

bool MotionAuthoringController::SetClipFrameSliceAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t frameIdx,
    std::uint32_t dirSlot,
    std::string_view sliceName,
    std::string_view materialName,
    float durationSec,
    bool flipX,
    bool flipY,
    float worldW,
    float worldH) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& c = next.clips[clipIdx];
    if (c.frames.size() <= frameIdx) c.frames.resize(frameIdx + 1u);
    auto& fr = c.frames[frameIdx];
    if (durationSec > 0.0f) fr.durationSec = durationSec;
    if (fr.dirs.size() <= dirSlot) fr.dirs.resize(dirSlot + 1u);
    auto& d = fr.dirs[dirSlot];
    d.materialName = materialName.empty() ? c.materialName : std::string(materialName);
    d.sliceName = std::string(sliceName);
    d.flipX = flipX;
    d.flipY = flipY;
    d.worldWidth = worldW;
    d.worldHeight = worldH;
    return Anim2dCommitAsset("Set Frame Slice", std::move(next), before);
}

bool MotionAuthoringController::AutoGroupSlicesToClipsAnim2D(
    std::string_view materialName,
    std::string_view baseColorPath,
    std::string_view normalMapPath,
    std::string_view emissiveMapPath,
    const std::vector<std::string>& sliceNames,
    std::int32_t dirModeOverride,
    float fps,
    std::uint32_t* outFirstClipIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || sliceNames.empty()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;

    const std::string effMat = materialName.empty() ? "default" : std::string(materialName);
    bool foundMat = false;
    for (auto& m : next.materials) {
        if (m.name == effMat) {
            if (!baseColorPath.empty()) m.baseColorPath = std::string(baseColorPath);
            if (!normalMapPath.empty()) m.normalMapPath = std::string(normalMapPath);
            if (!emissiveMapPath.empty()) m.emissiveMapPath = std::string(emissiveMapPath);
            foundMat = true;
            break;
        }
    }
    if (!foundMat) {
        aero_engine::anim2d::Anim2DMaterialDef m{};
        m.name = effMat;
        m.baseColorPath = std::string(baseColorPath);
        m.normalMapPath = std::string(normalMapPath);
        m.emissiveMapPath = std::string(emissiveMapPath);
        next.materials.push_back(std::move(m));
    }
    if (next.defaultMaterial.empty()) next.defaultMaterial = effMat;

    // Recognize common naming patterns:
    //  1) <action>_f<frame>_d<dir>  or <action>_d<dir>_f<frame>  or <action>_s<seq>_d<dir>
    //  2) <action>_f<frame>         or <action>_<frame>
    //  3) standalone slice -> single frame in "Action" / prefix clip
    struct Cell {
        int frame = 0;
        int dir = 0;
        std::string slice;
    };
    std::map<std::string, std::vector<Cell>> grouped;
    static const std::regex kRxFd("^([A-Za-z0-9_\\-]+?)[_\\-](?:f|s)(\\d+)[_\\-]d(\\d+)$", std::regex::icase);
    static const std::regex kRxDf("^([A-Za-z0-9_\\-]+?)[_\\-]d(\\d+)[_\\-](?:f|s)(\\d+)$", std::regex::icase);
    static const std::regex kRxF("^([A-Za-z0-9_\\-]+?)[_\\-]f?(\\d+)$", std::regex::icase);

    for (const auto& sl : sliceNames) {
        std::smatch m;
        if (std::regex_match(sl, m, kRxFd)) {
            grouped[m[1].str()].push_back({std::stoi(m[2].str()), std::stoi(m[3].str()), sl});
        } else if (std::regex_match(sl, m, kRxDf)) {
            grouped[m[1].str()].push_back({std::stoi(m[3].str()), std::stoi(m[2].str()), sl});
        } else if (std::regex_match(sl, m, kRxF)) {
            grouped[m[1].str()].push_back({std::stoi(m[2].str()), 0, sl});
        } else {
            grouped[sl].push_back({0, 0, sl});
        }
    }

    auto findOrCreateClip = [&](const std::string& cname, std::uint32_t& outIdx) -> aero_engine::anim2d::Anim2DClipDef& {
        for (std::uint32_t ci = 0u; ci < static_cast<std::uint32_t>(next.clips.size()); ++ci) {
            if (ToLowerStr(next.clips[ci].name) == ToLowerStr(cname)) {
                outIdx = ci;
                return next.clips[ci];
            }
        }
        outIdx = static_cast<std::uint32_t>(next.clips.size());
        next.clips.emplace_back();
        next.clips.back().name = cname;
        return next.clips.back();
    };

    if (next.layers.empty()) {
        next.layers.push_back(aero_engine::anim2d::Anim2DSmLayerDef{});
    }
    auto& baseLay = next.layers[0];

    std::uint32_t firstIdx = static_cast<std::uint32_t>(next.clips.size());
    bool anyClipSet = false;

    for (auto& [rawPrefix, cells] : grouped) {
        std::string cname = rawPrefix;
        if (!cname.empty()) {
            cname[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(cname[0])));
        }
        int maxFrame = 0, maxDir = 0;
        for (const auto& c : cells) {
            if (c.frame > maxFrame) maxFrame = c.frame;
            if (c.dir > maxDir) maxDir = c.dir;
        }
        aero_engine::anim2d::Anim2DDirectionMode dm = aero_engine::anim2d::Anim2DDirectionMode::Single;
        if (dirModeOverride >= 0 && dirModeOverride <= 5) {
            dm = static_cast<aero_engine::anim2d::Anim2DDirectionMode>(dirModeOverride);
        } else {
            if (maxDir >= 17) dm = aero_engine::anim2d::Anim2DDirectionMode::Way32;
            else if (maxDir >= 8) dm = aero_engine::anim2d::Anim2DDirectionMode::Way17FlipX;
            else if (maxDir >= 4) dm = aero_engine::anim2d::Anim2DDirectionMode::Way8;
            else if (maxDir >= 1) dm = aero_engine::anim2d::Anim2DDirectionMode::Way4;
        }

        std::uint32_t ci = 0u;
        auto& clip = findOrCreateClip(cname, ci);
        if (!anyClipSet) {
            firstIdx = ci;
            anyClipSet = true;
        }
        clip.materialName = effMat;
        clip.dirMode = dm;
        clip.fps = std::max(0.1f, fps);
        const int numDirs = static_cast<int>(aero_engine::anim2d::Anim2DControllerAsset::ExpectedDirSlotCount(dm));
        clip.frames.assign(static_cast<std::size_t>(maxFrame + 1), {});
        for (auto& fr : clip.frames) {
            fr.dirs.resize(static_cast<std::size_t>(std::max(numDirs, maxDir + 1)));
            for (auto& d : fr.dirs) d.materialName = effMat;
        }
        for (const auto& cell : cells) {
            auto& d = clip.frames[static_cast<std::size_t>(cell.frame)].dirs[static_cast<std::size_t>(cell.dir)];
            d.materialName = effMat;
            d.sliceName = cell.slice;
        }

        // Ensure State Machine has a corresponding state
        bool hasState = false;
        for (const auto& st : baseLay.states) {
            if (ToLowerStr(st.clipName) == ToLowerStr(clip.name) || ToLowerStr(st.name) == ToLowerStr(clip.name)) {
                hasState = true;
                break;
            }
        }
        if (!hasState) {
            aero_engine::anim2d::Anim2DSmStateDef st{};
            st.name = clip.name;
            st.clipName = clip.name;
            st.kind = aero_engine::anim2d::Anim2DSmStateKind::Clip;
            const std::size_t n = baseLay.states.size();
            st.editorX = 80.0f + static_cast<float>(n % 3u) * 220.0f;
            st.editorY = 80.0f + static_cast<float>(n / 3u) * 130.0f;
            baseLay.states.push_back(std::move(st));
        }
    }

    if (outFirstClipIdx) *outFirstClipIdx = firstIdx;
    if (anyClipSet) activeClipIdx_ = firstIdx;
    return Anim2dCommitAsset("Auto-Group Atlas Slices", std::move(next), before);
}

bool MotionAuthoringController::SetSocketKeyAnim2D(
    std::uint32_t clipIdxOrInvalidForActorDefault,
    std::string_view socketName,
    std::int32_t frameIdx,
    std::int32_t dirIdx,
    float x,
    float y,
    float rotationDeg,
    float scaleX,
    float scaleY,
    std::int32_t sortingOrderOffset,
    bool visible,
    bool inheritFlipX) {
    if (!IsAnim2d() || !anim2dAsset_ || socketName.empty()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    std::vector<aero_engine::anim2d::Anim2DSocketKey>* list = nullptr;
    if (clipIdxOrInvalidForActorDefault == MOTION_EDITOR_INVALID_INDEX) {
        list = &next.defaultSockets;
    } else if (clipIdxOrInvalidForActorDefault < next.clips.size()) {
        list = &next.clips[clipIdxOrInvalidForActorDefault].sockets;
    } else {
        return false;
    }

    aero_engine::anim2d::Anim2DSocketKey* target = nullptr;
    for (auto& sk : *list) {
        if (sk.socketName == socketName && sk.frameIndex == frameIdx && sk.dirIndex == dirIdx) {
            target = &sk;
            break;
        }
    }
    if (!target) {
        list->emplace_back();
        target = &list->back();
    }
    target->socketName = std::string(socketName);
    target->frameIndex = frameIdx;
    target->dirIndex = dirIdx;
    target->x = x;
    target->y = y;
    target->rotationDeg = rotationDeg;
    target->scaleX = scaleX;
    target->scaleY = scaleY;
    target->sortingOrderOffset = sortingOrderOffset;
    target->visible = visible;
    target->inheritFlipX = inheritFlipX;
    return Anim2dCommitAsset("Set 2D Socket Key " + target->socketName, std::move(next), before);
}

bool MotionAuthoringController::RemoveSocketKeyAnim2D(
    std::uint32_t clipIdxOrInvalidForActorDefault,
    std::uint32_t socketKeyIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    std::vector<aero_engine::anim2d::Anim2DSocketKey>* list = nullptr;
    if (clipIdxOrInvalidForActorDefault == MOTION_EDITOR_INVALID_INDEX) {
        list = &next.defaultSockets;
    } else if (clipIdxOrInvalidForActorDefault < next.clips.size()) {
        list = &next.clips[clipIdxOrInvalidForActorDefault].sockets;
    } else {
        return false;
    }
    if (socketKeyIdx >= list->size()) return false;
    list->erase(list->begin() + static_cast<std::ptrdiff_t>(socketKeyIdx));
    return Anim2dCommitAsset("Remove 2D Socket Key", std::move(next), before);
}

void MotionAuthoringController::Anim2dSetStateGraphNodePosition(
    std::uint32_t layerIdx,
    std::uint32_t stateIdx,
    float x,
    float y) {
    if (!IsAnim2d() || !anim2dAsset_) return;
    if (layerIdx >= anim2dAsset_->layers.size()) return;
    auto& states = anim2dAsset_->layers[layerIdx].states;
    if (stateIdx >= states.size()) return;
    states[stateIdx].editorX = x;
    states[stateIdx].editorY = y;
}

bool MotionAuthoringController::InsertFrameAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t afterFrameIdx,
    std::uint32_t* outFrameIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& c = next.clips[clipIdx];
    aero_engine::anim2d::Anim2DFrameDef newFr{};
    if (!c.frames.empty()) {
        const std::uint32_t srcIdx = std::min<std::uint32_t>(afterFrameIdx, static_cast<std::uint32_t>(c.frames.size() - 1u));
        newFr = c.frames[srcIdx];
        const std::uint32_t insertPos = srcIdx + 1u;
        for (auto& sk : c.sockets) {
            if (sk.frameIndex >= static_cast<std::int32_t>(insertPos)) {
                sk.frameIndex += 1;
            }
        }
        c.frames.insert(c.frames.begin() + static_cast<std::ptrdiff_t>(insertPos), std::move(newFr));
        if (outFrameIdx) *outFrameIdx = insertPos;
    } else {
        const std::uint32_t dirCnt = aero_engine::anim2d::Anim2DControllerAsset::ExpectedDirSlotCount(c.dirMode);
        newFr.dirs.resize(dirCnt);
        for (auto& d : newFr.dirs) d.materialName = c.materialName;
        c.frames.push_back(std::move(newFr));
        if (outFrameIdx) *outFrameIdx = 0u;
    }
    return Anim2dCommitAsset("Insert 2D Frame", std::move(next), before);
}

bool MotionAuthoringController::RemoveFrameAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t frameIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto& srcFrames = anim2dAsset_->clips[clipIdx].frames;
    if (srcFrames.size() <= 1u || frameIdx >= srcFrames.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& c = next.clips[clipIdx];
    c.frames.erase(c.frames.begin() + static_cast<std::ptrdiff_t>(frameIdx));
    c.sockets.erase(
        std::remove_if(c.sockets.begin(), c.sockets.end(), [frameIdx](const auto& sk) {
            return sk.frameIndex == static_cast<std::int32_t>(frameIdx);
        }),
        c.sockets.end());
    for (auto& sk : c.sockets) {
        if (sk.frameIndex > static_cast<std::int32_t>(frameIdx)) {
            sk.frameIndex -= 1;
        }
    }
    return Anim2dCommitAsset("Remove 2D Frame", std::move(next), before);
}

bool MotionAuthoringController::MoveFrameAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t fromIdx,
    std::uint32_t toIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    const auto frameCount = static_cast<std::uint32_t>(anim2dAsset_->clips[clipIdx].frames.size());
    if (fromIdx >= frameCount || toIdx >= frameCount) return false;
    if (fromIdx == toIdx) return true;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& c = next.clips[clipIdx];
    const auto fromS = static_cast<std::int32_t>(fromIdx);
    const auto toS = static_cast<std::int32_t>(toIdx);
    for (auto& sk : c.sockets) {
        if (sk.frameIndex == fromS) {
            sk.frameIndex = toS;
        } else if (fromS < toS && sk.frameIndex > fromS && sk.frameIndex <= toS) {
            sk.frameIndex -= 1;
        } else if (fromS > toS && sk.frameIndex >= toS && sk.frameIndex < fromS) {
            sk.frameIndex += 1;
        }
    }
    auto moved = std::move(c.frames[fromIdx]);
    c.frames.erase(c.frames.begin() + static_cast<std::ptrdiff_t>(fromIdx));
    c.frames.insert(c.frames.begin() + static_cast<std::ptrdiff_t>(toIdx), std::move(moved));
    return Anim2dCommitAsset("Reorder 2D Frame", std::move(next), before);
}

bool MotionAuthoringController::AppendFrameWithSliceAnim2D(
    std::uint32_t clipIdx,
    std::string_view sliceName,
    float durationSec,
    std::uint32_t* outFrameIdx) {
    return ApplyAtlasSlicesAnim2D(clipIdx, {std::string(sliceName)}, MOTION_EDITOR_INVALID_INDEX, {}, durationSec, outFrameIdx);
}

bool MotionAuthoringController::ApplyAtlasSlicesAnim2D(
    std::uint32_t clipIdx,
    const std::vector<std::string>& sliceNames,
    std::uint32_t replaceFromFrame,
    std::string_view materialName,
    float durationSec,
    std::uint32_t* outLastFrameIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size() || sliceNames.empty()) return false;
    if (std::any_of(sliceNames.begin(), sliceNames.end(), [](const auto& name) { return name.empty(); })) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& clip = next.clips[clipIdx];
    const auto originalCount = static_cast<std::uint32_t>(clip.frames.size());
    std::uint32_t frameIndex = std::min(replaceFromFrame, originalCount);
    const auto dirCount = std::max(1u, aero_engine::anim2d::Anim2DControllerAsset::ExpectedDirSlotCount(clip.dirMode));
    const auto appendSlot = std::min(Anim2dCurrentDirSlot(clipIdx, originalCount == 0u ? 0u : originalCount - 1u), dirCount - 1u);
    for (const auto& name : sliceNames) {
        const bool append = frameIndex == clip.frames.size();
        if (append) {
            const float previousDuration = clip.frames.empty() ? 0.0f : clip.frames.back().durationSec;
            auto& frame = clip.frames.emplace_back();
            frame.durationSec = previousDuration > 0.001f ? previousDuration : (clip.fps > 1.0f ? 1.0f / clip.fps : 0.1f);
            frame.dirs.resize(dirCount);
            for (auto& sample : frame.dirs) sample.materialName = clip.materialName;
        }
        auto& frame = clip.frames[frameIndex];
        const auto slot = append ? appendSlot : Anim2dCurrentDirSlot(clipIdx, frameIndex);
        if (frame.dirs.size() <= slot) frame.dirs.resize(slot + 1u);
        auto& sample = frame.dirs[slot];
        sample.sliceName = name;
        if (!materialName.empty()) sample.materialName = materialName;
        if (durationSec > (append ? 0.001f : 0.0f)) frame.durationSec = durationSec;
        ++frameIndex;
    }
    if (!Anim2dCommitAsset(replaceFromFrame < originalCount ? "Replace Atlas Frames" : "Append Atlas Frames", std::move(next), before)) return false;
    if (outLastFrameIdx) *outLastFrameIdx = frameIndex - 1u;
    return true;
}

bool MotionAuthoringController::Anim2dAddTrack(
    std::uint32_t clipIdx,
    std::uint32_t targetNodeLocalIdx,
    std::uint32_t* outTrackGlobalIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (targetNodeLocalIdx == 0u) {
        if (outTrackGlobalIdx) *outTrackGlobalIdx = ((clipIdx & 0xFFFFu) << 16u) | 0u;
        return InsertFrameAnim2D(clipIdx, Anim2dFrameIndexAtTime(clipIdx, currentTimeSec_), nullptr);
    }
    const std::uint32_t sockIdx = targetNodeLocalIdx - 1u;
    if (sockIdx >= anim2dAsset_->defaultSockets.size()) return false;
    const std::uint32_t localTr = 1u + sockIdx;
    const std::uint32_t trackGlobalIdx = ((clipIdx & 0xFFFFu) << 16u) | (localTr & 0xFFFFu);
    if (outTrackGlobalIdx) *outTrackGlobalIdx = trackGlobalIdx;
    return Anim2dAddKeyframe(trackGlobalIdx, motion_editor_keyframe_t{}, nullptr);
}

bool MotionAuthoringController::Anim2dAddKeyframe(
    std::uint32_t trackGlobalIdx,
    const motion_editor_keyframe_t& kf,
    std::uint32_t* outGlobalIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::uint32_t clipIdx = (trackGlobalIdx >> 16u) & 0xFFFFu;
    const std::uint32_t localTrackIdx = trackGlobalIdx & 0xFFFFu;
    if (clipIdx >= anim2dAsset_->clips.size()) return false;

    if (localTrackIdx == 0u) {
        const float tRef = (kf.time_sec > 0.0f) ? kf.time_sec : currentTimeSec_;
        const std::uint32_t curFr = Anim2dFrameIndexAtTime(clipIdx, tRef);
        std::uint32_t inserted = curFr;
        if (!InsertFrameAnim2D(clipIdx, curFr, &inserted)) return false;
        if (outGlobalIdx) *outGlobalIdx = ((clipIdx & 0xFFu) << 20u) | (inserted & 0xFFFu);
        return true;
    }

    const std::uint32_t sockIdx = localTrackIdx - 1u;
    if (sockIdx >= anim2dAsset_->defaultSockets.size()) return false;
    const auto& defSk = anim2dAsset_->defaultSockets[sockIdx];
    const float tRef = (kf.time_sec > 0.0f) ? kf.time_sec : currentTimeSec_;
    const std::uint32_t frameIdx = Anim2dFrameIndexAtTime(clipIdx, tRef);
    const std::uint32_t dirSlot = Anim2dCurrentDirSlot(clipIdx, frameIdx);

    float kx = defSk.x, ky = defSk.y, krot = defSk.rotationDeg;
    float ksx = defSk.scaleX, ksy = defSk.scaleY;
    bool kvis = defSk.visible;
    if (const auto* pose = GetAnim2DEvaluatedPose()) {
        for (const auto& esk : pose->sockets) {
            if (esk.name == defSk.socketName) {
                kx = (pose->mirrorX && defSk.inheritFlipX) ? -esk.localX : esk.localX;
                ky = esk.localY;
                krot = (pose->mirrorX && defSk.inheritFlipX) ? -esk.rotationDeg : esk.rotationDeg;
                ksx = esk.scaleX;
                ksy = esk.scaleY;
                kvis = esk.visible;
                break;
            }
        }
    }
    if (!SetSocketKeyAnim2D(
            clipIdx,
            defSk.socketName,
            static_cast<std::int32_t>(frameIdx),
            static_cast<std::int32_t>(dirSlot),
            kx, ky, krot, ksx, ksy, defSk.sortingOrderOffset, kvis, defSk.inheritFlipX)) {
        return false;
    }
    if (outGlobalIdx) *outGlobalIdx = ((clipIdx & 0xFFu) << 20u) | ((localTrackIdx & 0xFFu) << 12u) | (frameIdx & 0xFFFu);
    return true;
}

bool MotionAuthoringController::Anim2dRemoveKeyframe(
    std::uint32_t trackGlobalIdx,
    std::uint32_t keyframeLocalIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::uint32_t clipIdx = (trackGlobalIdx >> 16u) & 0xFFFFu;
    const std::uint32_t localTrackIdx = trackGlobalIdx & 0xFFFFu;
    if (clipIdx >= anim2dAsset_->clips.size()) return false;

    if (localTrackIdx == 0u) {
        return RemoveFrameAnim2D(clipIdx, keyframeLocalIdx);
    }

    const std::uint32_t sockIdx = localTrackIdx - 1u;
    if (sockIdx >= anim2dAsset_->defaultSockets.size()) return false;
    const auto refs = CollectResolvedSocketKeysForTrack(
        *anim2dAsset_, clipIdx, anim2dAsset_->defaultSockets[sockIdx].socketName, anim2dDir32_);
    if (keyframeLocalIdx >= refs.size()) return false;
    return RemoveSocketKeyAnim2D(clipIdx, refs[keyframeLocalIdx].rawSocketIdx);
}

bool MotionAuthoringController::Anim2dAutoKeyNodeTransform(std::uint32_t nodeLocalIdx, float timeSec) {
    if (!autoKeyEnabled_ || !IsAnim2d() || !anim2dAsset_ || nodeLocalIdx == 0u) return false;
    const std::uint32_t sockIdx = nodeLocalIdx - 1u;
    if (sockIdx >= anim2dAsset_->defaultSockets.size() || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    const std::uint32_t trackGlobalIdx = ((activeClipIdx_ & 0xFFFFu) << 16u) | ((1u + sockIdx) & 0xFFFFu);
    motion_editor_keyframe_t kf{};
    kf.time_sec = std::max(0.0f, timeSec);
    return Anim2dAddKeyframe(trackGlobalIdx, kf, nullptr);
}

bool MotionAuthoringController::SetControllerScriptAnim2D(std::string_view scriptPath) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.controllerScript = std::string(scriptPath);
    return Anim2dCommitAsset("Set 2D Controller Script", std::move(next), before);
}

bool MotionAuthoringController::AddOverlayAnim2D(
    std::uint32_t clipIdx,
    const aero_engine::anim2d::Anim2DOverlayDef& ov,
    std::uint32_t* outIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& list = next.clips[clipIdx].overlays;
    const std::uint32_t idx = static_cast<std::uint32_t>(list.size());
    list.push_back(ov);
    if (outIdx) *outIdx = idx;
    return Anim2dCommitAsset("Add 2D Overlay FX", std::move(next), before);
}

bool MotionAuthoringController::PatchOverlayAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t ovIdx,
    const aero_engine::anim2d::Anim2DOverlayDef& ov,
    std::string mergeKey) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (ovIdx >= anim2dAsset_->clips[clipIdx].overlays.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.clips[clipIdx].overlays[ovIdx] = ov;
    return Anim2dCommitAsset("Edit 2D Overlay FX", std::move(next), before, std::move(mergeKey));
}

bool MotionAuthoringController::RemoveOverlayAnim2D(std::uint32_t clipIdx, std::uint32_t ovIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (ovIdx >= anim2dAsset_->clips[clipIdx].overlays.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.clips[clipIdx].overlays.erase(
        next.clips[clipIdx].overlays.begin() + static_cast<std::ptrdiff_t>(ovIdx));
    return Anim2dCommitAsset("Remove 2D Overlay FX", std::move(next), before);
}

bool MotionAuthoringController::AddScriptActionAnim2D(
    std::uint32_t clipIdx,
    const aero_engine::anim2d::Anim2DScriptActionDef& sa,
    std::uint32_t* outIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& list = next.clips[clipIdx].scriptActions;
    const std::uint32_t idx = static_cast<std::uint32_t>(list.size());
    list.push_back(sa);
    if (outIdx) *outIdx = idx;
    return Anim2dCommitAsset("Add 2D Script Action", std::move(next), before);
}

bool MotionAuthoringController::PatchScriptActionAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t saIdx,
    const aero_engine::anim2d::Anim2DScriptActionDef& sa,
    std::string mergeKey) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (saIdx >= anim2dAsset_->clips[clipIdx].scriptActions.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.clips[clipIdx].scriptActions[saIdx] = sa;
    return Anim2dCommitAsset("Edit 2D Script Action", std::move(next), before, std::move(mergeKey));
}

bool MotionAuthoringController::RemoveScriptActionAnim2D(std::uint32_t clipIdx, std::uint32_t saIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (saIdx >= anim2dAsset_->clips[clipIdx].scriptActions.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.clips[clipIdx].scriptActions.erase(
        next.clips[clipIdx].scriptActions.begin() + static_cast<std::ptrdiff_t>(saIdx));
    return Anim2dCommitAsset("Remove 2D Script Action", std::move(next), before);
}

bool MotionAuthoringController::AddDefaultColliderAnim2D(
    const aero_engine::anim2d::Anim2DColliderDef& col,
    std::uint32_t* outIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    const std::uint32_t idx = static_cast<std::uint32_t>(next.defaultColliders.size());
    next.defaultColliders.push_back(col);
    if (outIdx) *outIdx = idx;
    return Anim2dCommitAsset("Add Shared 2D Collider", std::move(next), before);
}

bool MotionAuthoringController::PatchColliderAnim2D(
    std::uint32_t clipIdxOrInvalidForDefault,
    std::uint32_t colIdx,
    const aero_engine::anim2d::Anim2DColliderDef& col,
    std::string mergeKey) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    if (clipIdxOrInvalidForDefault == MOTION_EDITOR_INVALID_INDEX) {
        if (colIdx >= next.defaultColliders.size()) return false;
        next.defaultColliders[colIdx] = col;
    } else {
        if (clipIdxOrInvalidForDefault >= next.clips.size()) return false;
        if (colIdx >= next.clips[clipIdxOrInvalidForDefault].colliders.size()) return false;
        next.clips[clipIdxOrInvalidForDefault].colliders[colIdx] = col;
    }
    return Anim2dCommitAsset("Edit 2D Collider", std::move(next), before, std::move(mergeKey));
}

bool MotionAuthoringController::RemoveDefaultColliderAnim2D(std::uint32_t defColIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || defColIdx >= anim2dAsset_->defaultColliders.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.defaultColliders.erase(
        next.defaultColliders.begin() + static_cast<std::ptrdiff_t>(defColIdx));
    return Anim2dCommitAsset("Remove Shared 2D Collider", std::move(next), before);
}

bool MotionAuthoringController::SetSocketFlagsAnim2D(std::uint32_t sockIdx, bool visible, bool locked) {
    if (!IsAnim2d() || !anim2dAsset_ || sockIdx >= anim2dAsset_->defaultSockets.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.defaultSockets[sockIdx].visible = visible;
    next.defaultSockets[sockIdx].locked = locked;
    return Anim2dCommitAsset("Toggle 2D Socket Flags", std::move(next), before);
}

bool MotionAuthoringController::EnsureTwoLayersAnim2D() {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    bool changed = false;
    auto next = *anim2dAsset_;
    if (next.layers.empty()) {
        aero_engine::anim2d::Anim2DSmLayerDef baseLay{};
        baseLay.name = "Base";
        baseLay.entryState = next.clips.empty() ? "" : next.clips[0].name;
        baseLay.defaultWeight = 1.0f;
        baseLay.enabled = true;
        baseLay.blendMode = aero_engine::anim2d::Anim2DLayerBlendMode::Override;
        if (!next.clips.empty()) {
            aero_engine::anim2d::Anim2DSmStateDef st{};
            st.name = next.clips[0].name;
            st.kind = aero_engine::anim2d::Anim2DSmStateKind::Clip;
            st.clipName = next.clips[0].name;
            st.editorX = 220.0f;
            st.editorY = 120.0f;
            baseLay.states.push_back(std::move(st));
        }
        next.layers.push_back(std::move(baseLay));
        changed = true;
    }
    if (next.layers.size() < 2u) {
        aero_engine::anim2d::Anim2DSmLayerDef ovLay{};
        ovLay.name = "Overlay";
        ovLay.entryState = "Empty";
        ovLay.defaultWeight = 1.0f;
        ovLay.enabled = true;
        ovLay.blendMode = aero_engine::anim2d::Anim2DLayerBlendMode::Additive;
        aero_engine::anim2d::Anim2DSmStateDef stAny{};
        stAny.name = "AnyState";
        stAny.kind = aero_engine::anim2d::Anim2DSmStateKind::AnyState;
        stAny.editorX = 60.0f;
        stAny.editorY = 240.0f;
        ovLay.states.push_back(std::move(stAny));
        aero_engine::anim2d::Anim2DSmStateDef stEmpty{};
        stEmpty.name = "Empty";
        stEmpty.kind = aero_engine::anim2d::Anim2DSmStateKind::Empty;
        stEmpty.editorX = 220.0f;
        stEmpty.editorY = 120.0f;
        ovLay.states.push_back(std::move(stEmpty));
        next.layers.push_back(std::move(ovLay));
        changed = true;
    }
    if (!changed) return true;
    next.RebuildLookup();
    anim2dAsset_ = std::make_shared<aero_engine::anim2d::Anim2DControllerAsset>(std::move(next));
    Anim2dRebuildRuntime();
    return true;
}

bool MotionAuthoringController::SetLayerConfigAnim2D(
    std::uint32_t layerIdx,
    bool enabled,
    float weight,
    std::uint8_t blendMode) {
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& lay = next.layers[layerIdx];
    lay.enabled = enabled;
    lay.defaultWeight = std::clamp(weight, 0.0f, 1.0f);
    lay.blendMode = (blendMode == 1u)
        ? aero_engine::anim2d::Anim2DLayerBlendMode::Additive
        : aero_engine::anim2d::Anim2DLayerBlendMode::Override;
    return Anim2dCommitAsset("Configure Layer " + lay.name, std::move(next), before);
}

bool MotionAuthoringController::AddBlendSpace2DStateAnim2D(
    std::uint32_t layerIdx,
    std::string_view name,
    std::string_view paramX,
    std::string_view paramY,
    float editorX,
    float editorY,
    std::uint32_t* outStateLocalIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    if (layerIdx >= next.layers.size()) return false;
    auto ensureParam = [&](std::string_view pName, float defVal) {
        if (pName.empty()) return;
        for (const auto& p : next.params) {
            if (p.name == pName) return;
        }
        aero_engine::anim2d::Anim2DSmParamDef np{};
        np.name = std::string(pName);
        np.kind = aero_engine::anim2d::Anim2DParamKind::Float;
        np.defaultValue = defVal;
        next.params.push_back(std::move(np));
    };
    const std::string px = paramX.empty() ? "MoveX" : std::string(paramX);
    const std::string py = paramY.empty() ? "MoveY" : std::string(paramY);
    ensureParam(px, 0.0f);
    ensureParam(py, -1.0f);

    auto& lay = next.layers[layerIdx];
    aero_engine::anim2d::Anim2DSmStateDef st{};
    st.name = name.empty() ? ("BlendSpace_" + std::to_string(lay.states.size())) : std::string(name);
    st.kind = aero_engine::anim2d::Anim2DSmStateKind::BlendSpace2D;
    st.blendParamX = px;
    st.blendParamY = py;
    st.editorX = editorX;
    st.editorY = editorY;
    if (!next.clips.empty()) {
        st.blendPoints.push_back({next.clips[0].name, 0.0f, -1.0f, false, aero_engine::anim2d::kInvalidIndex});
    }
    const std::uint32_t idx = static_cast<std::uint32_t>(lay.states.size());
    lay.states.push_back(std::move(st));
    selectedStateIdx_ = idx;
    if (outStateLocalIdx) *outStateLocalIdx = idx;
    return Anim2dCommitAsset("Add BlendSpace2D " + lay.states[idx].name, std::move(next), before);
}

bool MotionAuthoringController::SetBlendSpace2DParamsAnim2D(
    std::uint32_t layerIdx,
    std::uint32_t stateIdx,
    std::string_view paramX,
    std::string_view paramY) {
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& st = next.layers[layerIdx].states[stateIdx];
    if (!paramX.empty()) st.blendParamX = std::string(paramX);
    if (!paramY.empty()) st.blendParamY = std::string(paramY);
    return Anim2dCommitAsset("Set BlendSpace2D Params", std::move(next), before);
}

bool MotionAuthoringController::AddOrPatchBlendPoint2DAnim2D(
    std::uint32_t layerIdx,
    std::uint32_t stateIdx,
    std::int32_t pointIdx,
    std::string_view clipName,
    float x,
    float y,
    bool flipX) {
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& st = next.layers[layerIdx].states[stateIdx];
    st.kind = aero_engine::anim2d::Anim2DSmStateKind::BlendSpace2D;
    const float cx = std::clamp(x, -1.0f, 1.0f);
    const float cy = std::clamp(y, -1.0f, 1.0f);
    if (pointIdx >= 0 && static_cast<std::size_t>(pointIdx) < st.blendPoints.size()) {
        auto& bp = st.blendPoints[static_cast<std::size_t>(pointIdx)];
        if (!clipName.empty()) bp.clipName = std::string(clipName);
        bp.x = cx;
        bp.y = cy;
        bp.flipX = flipX;
    } else {
        std::string effClip = std::string(clipName);
        if (effClip.empty() && !next.clips.empty()) effClip = next.clips[0].name;
        if (effClip.empty()) return false;
        st.blendPoints.push_back({effClip, cx, cy, flipX, aero_engine::anim2d::kInvalidIndex});
    }
    return Anim2dCommitAsset("Edit BlendSpace2D Point", std::move(next), before);
}

bool MotionAuthoringController::RemoveBlendPoint2DAnim2D(
    std::uint32_t layerIdx,
    std::uint32_t stateIdx,
    std::uint32_t pointIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    auto& pts = anim2dAsset_->layers[layerIdx].states[stateIdx].blendPoints;
    if (pointIdx >= pts.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& npts = next.layers[layerIdx].states[stateIdx].blendPoints;
    npts.erase(npts.begin() + static_cast<std::ptrdiff_t>(pointIdx));
    return Anim2dCommitAsset("Remove BlendSpace2D Point", std::move(next), before);
}

bool MotionAuthoringController::ApplyBlendSpace2DPresetAnim2D(
    std::uint32_t layerIdx,
    std::uint32_t stateIdx,
    std::uint8_t presetKind) {
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& st = next.layers[layerIdx].states[stateIdx];
    st.kind = aero_engine::anim2d::Anim2DSmStateKind::BlendSpace2D;
    const std::string fallbackClip = !next.clips.empty() ? next.clips[0].name : std::string("Idle");
    auto pickClip = [&](std::initializer_list<const char*> hints) -> std::string {
        for (const char* h : hints) {
            const std::string hl = ToLowerStr(h);
            for (const auto& c : next.clips) {
                if (ToLowerStr(c.name).find(hl) != std::string::npos) return c.name;
            }
        }
        return fallbackClip;
    };
    st.blendPoints.clear();
    if (presetKind == 2u) {
        const std::string rightClip = pickClip({"_e", "right", "run", "walk"});
        st.blendPoints.push_back({rightClip, 1.0f, 0.0f, false, aero_engine::anim2d::kInvalidIndex});
        st.blendPoints.push_back({rightClip, -1.0f, 0.0f, true, aero_engine::anim2d::kInvalidIndex});
    } else if (presetKind == 1u) {
        const std::string nC = pickClip({"_n", "north", "up"});
        const std::string sC = pickClip({"_s", "south", "down"});
        const std::string eC = pickClip({"_e", "east", "right"});
        const std::string wC = pickClip({"_w", "west", "left"});
        st.blendPoints.push_back({nC, 0.0f, 1.0f, false, aero_engine::anim2d::kInvalidIndex});
        st.blendPoints.push_back({pickClip({"_ne"}), 0.707f, 0.707f, false, aero_engine::anim2d::kInvalidIndex});
        st.blendPoints.push_back({eC, 1.0f, 0.0f, false, aero_engine::anim2d::kInvalidIndex});
        st.blendPoints.push_back({pickClip({"_se"}), 0.707f, -0.707f, false, aero_engine::anim2d::kInvalidIndex});
        st.blendPoints.push_back({sC, 0.0f, -1.0f, false, aero_engine::anim2d::kInvalidIndex});
        st.blendPoints.push_back({pickClip({"_sw"}), -0.707f, -0.707f, wC == fallbackClip, aero_engine::anim2d::kInvalidIndex});
        st.blendPoints.push_back({wC == fallbackClip ? eC : wC, -1.0f, 0.0f, wC == fallbackClip, aero_engine::anim2d::kInvalidIndex});
        st.blendPoints.push_back({pickClip({"_nw"}), -0.707f, 0.707f, wC == fallbackClip, aero_engine::anim2d::kInvalidIndex});
    } else {
        const std::string nC = pickClip({"_n", "north", "up"});
        const std::string sC = pickClip({"_s", "south", "down"});
        const std::string eC = pickClip({"_e", "east", "right"});
        const std::string wC = pickClip({"_w", "west", "left"});
        st.blendPoints.push_back({nC, 0.0f, 1.0f, false, aero_engine::anim2d::kInvalidIndex});
        st.blendPoints.push_back({sC, 0.0f, -1.0f, false, aero_engine::anim2d::kInvalidIndex});
        st.blendPoints.push_back({eC, 1.0f, 0.0f, false, aero_engine::anim2d::kInvalidIndex});
        st.blendPoints.push_back({wC == fallbackClip ? eC : wC, -1.0f, 0.0f, wC == fallbackClip, aero_engine::anim2d::kInvalidIndex});
    }
    return Anim2dCommitAsset("Apply BlendSpace2D Preset", std::move(next), before);
}

bool MotionAuthoringController::DuplicateClipAnim2D(std::uint32_t clipIdx, std::uint32_t* outClipIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto copy = next.clips[clipIdx];
    copy.name = copy.name + "_Copy";
    copy.groupName.clear();
    const std::uint32_t idx = static_cast<std::uint32_t>(next.clips.size());
    next.clips.push_back(std::move(copy));
    activeClipIdx_ = idx;
    if (outClipIdx) *outClipIdx = idx;
    return Anim2dCommitAsset("Duplicate 2D Clip", std::move(next), before);
}

bool MotionAuthoringController::AddPartAnim2D(
    std::string_view name,
    std::string_view parentName,
    std::uint8_t partKind,
    std::string_view materialName,
    float x,
    float y,
    std::uint32_t* outPartIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    const bool isRoot = partKind == static_cast<std::uint8_t>(aero_engine::anim2d::Anim2DPartKind::Root);
    if (isRoot && (!next.parts.empty() || !parentName.empty())) return false;
    if (next.parts.empty() && !isRoot) {
        aero_engine::anim2d::Anim2DPartDef rootPt{};
        rootPt.name = next.name.empty() ? "ActorRoot" : next.name;
        rootPt.kind = aero_engine::anim2d::Anim2DPartKind::Root;
        next.parts.push_back(rootPt);
        aero_engine::anim2d::Anim2DPartDef bodyPt{};
        bodyPt.name = "BodySprite";
        bodyPt.parentName = rootPt.name;
        bodyPt.kind = aero_engine::anim2d::Anim2DPartKind::AnimatedSprite;
        bodyPt.materialName = next.defaultMaterial;
        next.parts.push_back(std::move(bodyPt));
        for (const auto& sk : next.defaultSockets) {
            aero_engine::anim2d::Anim2DPartDef sPt{};
            sPt.name = sk.socketName;
            sPt.parentName = "BodySprite";
            sPt.kind = aero_engine::anim2d::Anim2DPartKind::Socket;
            sPt.x = sk.x; sPt.y = sk.y; sPt.rotationDeg = sk.rotationDeg; sPt.visible = sk.visible;
            next.parts.push_back(std::move(sPt));
        }
        aero_engine::anim2d::Anim2DPartDef apPt{};
        apPt.name = "AnimationPlayer";
        apPt.parentName = rootPt.name;
        apPt.kind = aero_engine::anim2d::Anim2DPartKind::AnimationPlayer;
        next.parts.push_back(std::move(apPt));
        aero_engine::anim2d::Anim2DPartDef atPt{};
        atPt.name = "AnimationTree";
        atPt.parentName = rootPt.name;
        atPt.kind = aero_engine::anim2d::Anim2DPartKind::AnimationTree;
        next.parts.push_back(std::move(atPt));
    }
    aero_engine::anim2d::Anim2DPartDef pt{};
    pt.name = name.empty() ? ("Part_" + std::to_string(next.parts.size())) : std::string(name);
    if (std::any_of(next.parts.begin(), next.parts.end(), [&](const auto& existing) { return existing.name == pt.name; })) return false;
    if (!isRoot) {
        pt.parentName = parentName.empty() ? next.parts.front().name : std::string(parentName);
        if (std::none_of(next.parts.begin(), next.parts.end(), [&](const auto& existing) { return existing.name == pt.parentName; })) return false;
    }
    if (partKind <= static_cast<std::uint8_t>(aero_engine::anim2d::Anim2DPartKind::AnimationTree)) {
        pt.kind = static_cast<aero_engine::anim2d::Anim2DPartKind>(partKind);
    }
    pt.materialName = materialName.empty() ? next.defaultMaterial : std::string(materialName);
    pt.x = x;
    pt.y = y;
    if (pt.kind == aero_engine::anim2d::Anim2DPartKind::Hitbox) {
        pt.halfW = 0.5f;
        pt.halfH = 0.5f;
    }
    const std::uint32_t idx = static_cast<std::uint32_t>(next.parts.size());
    std::string desc = "Add 2D Part " + pt.name;
    next.parts.push_back(std::move(pt));
    if (outPartIdx) *outPartIdx = idx;
    selectedNodeIdx_ = idx;
    return Anim2dCommitAsset(std::move(desc), std::move(next), before);
}

bool MotionAuthoringController::RemovePartAnim2D(std::uint32_t partIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || partIdx >= anim2dAsset_->parts.size()) return false;
    if (partIdx == 0u && anim2dAsset_->parts.size() > 1u) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    const std::string deadName = next.parts[partIdx].name;
    const std::string deadParent = next.parts[partIdx].parentName;
    next.parts.erase(next.parts.begin() + static_cast<std::ptrdiff_t>(partIdx));
    for (auto& pt : next.parts) {
        if (pt.parentName == deadName) pt.parentName = deadParent;
    }
    for (auto& clip : next.clips) {
        clip.partTracks.erase(
            std::remove_if(clip.partTracks.begin(), clip.partTracks.end(), [&](const auto& tr) {
                return tr.partName == deadName;
            }),
            clip.partTracks.end());
    }
    for (auto& lay : next.layers) {
        lay.partMask.erase(
            std::remove_if(lay.partMask.begin(), lay.partMask.end(), [&](const auto& pm) {
                return pm == deadName;
            }),
            lay.partMask.end());
    }
    selectedNodeIdx_ = next.parts.empty() ? 0u : std::min<std::uint32_t>(partIdx, static_cast<std::uint32_t>(next.parts.size() - 1u));
    return Anim2dCommitAsset("Remove 2D Part " + deadName, std::move(next), before);
}

bool MotionAuthoringController::SetPartVisibleAnim2D(std::uint32_t partIdx, bool visible) {
    if (!IsAnim2d() || !anim2dAsset_ || partIdx >= anim2dAsset_->parts.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.parts[partIdx].visible = visible;
    std::string desc = std::string(visible ? "Show " : "Hide ") + next.parts[partIdx].name;
    return Anim2dCommitAsset(std::move(desc), std::move(next), before);
}

bool MotionAuthoringController::SetPartDirSourceAnim2D(
    std::uint32_t partIdx,
    std::string_view dirSourceParam,
    std::uint8_t dirMode) {
    if (!IsAnim2d() || !anim2dAsset_ || partIdx >= anim2dAsset_->parts.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& pt = next.parts[partIdx];
    pt.dirSourceParam = std::string(dirSourceParam);
    if (dirMode <= static_cast<std::uint8_t>(aero_engine::anim2d::Anim2DDirectionMode::Way32)) {
        pt.dirMode = static_cast<aero_engine::anim2d::Anim2DDirectionMode>(dirMode);
    }
    if (!pt.dirSourceParam.empty()) {
        bool hasParam = false;
        for (const auto& p : next.params) {
            if (p.name == pt.dirSourceParam) { hasParam = true; break; }
        }
        if (!hasParam) {
            aero_engine::anim2d::Anim2DSmParamDef np{};
            np.name = pt.dirSourceParam;
            np.kind = aero_engine::anim2d::Anim2DParamKind::Float;
            np.defaultValue = 0.0f;
            next.params.push_back(std::move(np));
        }
    }
    return Anim2dCommitAsset("Set Part DirSource", std::move(next), before);
}

bool MotionAuthoringController::AddPartSpriteFramesSeqAnim2D(
    std::uint32_t partIdx,
    std::string_view seqName,
    std::string_view materialName,
    std::uint8_t dirMode,
    std::uint8_t loopMode,
    float fps,
    const std::vector<std::string>& sliceNames) {
    if (!IsAnim2d() || !anim2dAsset_ || partIdx >= anim2dAsset_->parts.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& pt = next.parts[partIdx];
    aero_engine::anim2d::Anim2DSpriteFramesSeqDef seq{};
    seq.name = seqName.empty() ? ("seq_" + std::to_string(pt.spriteFrames.size())) : std::string(seqName);
    seq.materialName = materialName.empty() ? pt.materialName : std::string(materialName);
    if (dirMode <= static_cast<std::uint8_t>(aero_engine::anim2d::Anim2DDirectionMode::Way32)) {
        seq.dirMode = static_cast<aero_engine::anim2d::Anim2DDirectionMode>(dirMode);
    }
    if (loopMode <= static_cast<std::uint8_t>(aero_engine::anim2d::Anim2DLoopMode::PingPong)) {
        seq.loopMode = static_cast<aero_engine::anim2d::Anim2DLoopMode>(loopMode);
    }
    seq.fps = std::max(0.1f, fps);
    for (const auto& sl : sliceNames) {
        aero_engine::anim2d::Anim2DFrameDef fr{};
        fr.dirs.push_back(aero_engine::anim2d::Anim2DSpriteSample{
            seq.materialName, sl, false, false, pt.pivotX, pt.pivotY, pt.worldWidth, pt.worldHeight});
        seq.frames.push_back(std::move(fr));
    }
    if (pt.defaultSeqName.empty()) {
        pt.defaultSeqName = seq.name;
    }
    std::string desc = "Add Part SpriteFrames " + seq.name;
    pt.spriteFrames.push_back(std::move(seq));
    return Anim2dCommitAsset(std::move(desc), std::move(next), before);
}

bool MotionAuthoringController::AddPartDirAnchorAnim2D(
    std::uint32_t partIdx,
    std::int32_t dir32,
    float x,
    float y,
    float rotationDeg,
    std::int32_t sortingOrderOffset) {
    if (!IsAnim2d() || !anim2dAsset_ || partIdx >= anim2dAsset_->parts.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& pt = next.parts[partIdx];
    const std::int32_t clampedDir = std::clamp(dir32, 0, 31);
    aero_engine::anim2d::Anim2DSocketDirAnchor* existing = nullptr;
    for (auto& a : pt.dirAnchors) {
        if (a.dir32 == clampedDir) { existing = &a; break; }
    }
    if (existing) {
        existing->x = x;
        existing->y = y;
        existing->rotationDeg = rotationDeg;
        existing->sortingOrderOffset = sortingOrderOffset;
    } else {
        pt.dirAnchors.push_back({clampedDir, x, y, rotationDeg, sortingOrderOffset});
    }
    return Anim2dCommitAsset("Set Part Dir Anchor", std::move(next), before);
}

bool MotionAuthoringController::AddClipPartTrackAnim2D(
    std::uint32_t clipIdx,
    std::string_view partName,
    std::string_view spriteSeqName,
    bool hasVisible,
    bool visible,
    float x,
    float y,
    float rotationDeg) {
    if (!IsAnim2d() || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size() || partName.empty()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    auto& clip = next.clips[clipIdx];
    aero_engine::anim2d::Anim2DClipPartTrackDef tr{};
    tr.partName = std::string(partName);
    tr.spriteSeqName = std::string(spriteSeqName);
    tr.hasVisible = hasVisible;
    tr.visible = visible;
    tr.offsetX = x;
    tr.offsetY = y;
    tr.rotationDeg = rotationDeg;
    clip.partTracks.push_back(std::move(tr));
    return Anim2dCommitAsset("Add Clip Part Track " + std::string(partName), std::move(next), before);
}

bool MotionAuthoringController::AddLayerAnim2D(
    std::string_view name,
    std::uint8_t blendMode,
    float weight,
    bool enabled,
    const std::vector<std::string>& partMask,
    std::uint32_t* outLayerIdx) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    aero_engine::anim2d::Anim2DSmLayerDef lay{};
    lay.name = name.empty() ? ("Layer_" + std::to_string(next.layers.size())) : std::string(name);
    lay.blendMode = (blendMode == 1u)
        ? aero_engine::anim2d::Anim2DLayerBlendMode::Additive
        : aero_engine::anim2d::Anim2DLayerBlendMode::Override;
    lay.defaultWeight = std::clamp(weight, 0.0f, 1.0f);
    lay.enabled = enabled;
    lay.partMask = partMask;
    lay.entryState = "Empty";
    aero_engine::anim2d::Anim2DSmStateDef stEmpty{};
    stEmpty.name = "Empty";
    stEmpty.kind = aero_engine::anim2d::Anim2DSmStateKind::Empty;
    stEmpty.editorX = 220.0f;
    stEmpty.editorY = 120.0f;
    lay.states.push_back(std::move(stEmpty));
    const std::uint32_t idx = static_cast<std::uint32_t>(next.layers.size());
    std::string desc = "Add Layer " + lay.name;
    next.layers.push_back(std::move(lay));
    if (outLayerIdx) *outLayerIdx = idx;
    return Anim2dCommitAsset(std::move(desc), std::move(next), before);
}

bool MotionAuthoringController::RemoveLayerAnim2D(std::uint32_t layerIdx) {
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx == 0u || layerIdx >= anim2dAsset_->layers.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    const std::string deadName = next.layers[layerIdx].name;
    next.layers.erase(next.layers.begin() + static_cast<std::ptrdiff_t>(layerIdx));
    return Anim2dCommitAsset("Remove Layer " + deadName, std::move(next), before);
}

bool MotionAuthoringController::SetLayerPartMaskAnim2D(
    std::uint32_t layerIdx,
    const std::vector<std::string>& partMask) {
    if (!IsAnim2d() || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    const std::string before = anim2dAsset_->SerializeToText();
    auto next = *anim2dAsset_;
    next.layers[layerIdx].partMask = partMask;
    std::string desc = "Set Layer Part Mask " + next.layers[layerIdx].name;
    return Anim2dCommitAsset(std::move(desc), std::move(next), before);
}

} // namespace aero_studio
