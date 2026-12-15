#include "aero_studio/editors/MotionAuthoringController.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <sstream>

namespace aero_studio {

namespace {

using namespace aero_engine::anim2d;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

class Anim2dAssetSnapshotCommand final : public IEditorCommand {
public:
    Anim2dAssetSnapshotCommand(
        std::string description,
        std::string mergeKey,
        std::shared_ptr<const Anim2DControllerAsset> beforeAsset,
        std::shared_ptr<const Anim2DControllerAsset> afterAsset,
        std::function<bool(std::shared_ptr<const Anim2DControllerAsset>)> applyFn)
        : description_(std::move(description)),
          mergeKey_(std::move(mergeKey)),
          beforeAsset_(std::move(beforeAsset)),
          afterAsset_(std::move(afterAsset)),
          applyFn_(std::move(applyFn)) {}

    [[nodiscard]] std::string Description() const override { return description_; }
    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }

    bool Execute() override {
        return applyFn_ && afterAsset_ && applyFn_(afterAsset_);
    }

    void Undo() override {
        if (applyFn_ && beforeAsset_) {
            (void)applyFn_(beforeAsset_);
        }
    }

    bool TryMergeWith(const IEditorCommand& newer) override {
        if (mergeKey_.empty() || newer.MergeKey() != mergeKey_) return false;
        const auto* other = dynamic_cast<const Anim2dAssetSnapshotCommand*>(&newer);
        if (!other || !other->afterAsset_) return false;
        afterAsset_ = other->afterAsset_;
        description_ = other->description_;
        return true;
    }

private:
    std::string description_;
    std::string mergeKey_;
    std::shared_ptr<const Anim2DControllerAsset> beforeAsset_;
    std::shared_ptr<const Anim2DControllerAsset> afterAsset_;
    std::function<bool(std::shared_ptr<const Anim2DControllerAsset>)> applyFn_;
};

std::uint64_t MakeSmNodePosKey(std::uint32_t layerIdx, std::uint32_t stateIdx) noexcept {
    return (static_cast<std::uint64_t>(layerIdx) << 32u) | static_cast<std::uint64_t>(stateIdx);
}

std::string ToLowerAscii(std::string_view s) {
    std::string out(s);
    for (char& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

void RecomputeVisualTrackFrameStarts(Anim2DVisualTrackDef& vt, float fallbackFps) {
    if (vt.frames.empty()) return;
    const float defDur = 1.0f / std::max(0.1f, fallbackFps);
    float t = std::max(0.0f, vt.frames.front().startTimeSec);
    for (auto& vf : vt.frames) {
        vf.durationSec = std::max(0.01f, (vf.durationSec > 0.0f) ? vf.durationSec : defDur);
        vf.startTimeSec = t;
        t += vf.durationSec;
    }
}

std::string MakeUniqueClipName(const Anim2DControllerAsset& asset, std::string_view desired) {
    const std::string base = desired.empty() ? std::string("Anim") : std::string(desired);
    auto exists = [&](const std::string& cand) {
        for (const auto& c : asset.clips) {
            if (c.name == cand) return true;
        }
        return false;
    };
    if (!exists(base)) return base;
    for (int suffix = 2; suffix < 10000; ++suffix) {
        const std::string cand = base + "_" + std::to_string(suffix);
        if (!exists(cand)) return cand;
    }
    return base + "_New";
}

void SortTrackKeyframes(std::vector<Anim2DTrackKeyframe>& kfs) {
    std::stable_sort(
        kfs.begin(),
        kfs.end(),
        [](const Anim2DTrackKeyframe& a, const Anim2DTrackKeyframe& b) {
            return a.timeSec < b.timeSec;
        });
}

std::vector<Anim2DTrackKeyframe>* ResolveTrackKeyframesMut(
    Anim2DClipDef& clip,
    std::string_view kind,
    std::uint32_t idx) noexcept {
    if (kind == "visual" || kind == "body") {
        if (idx < clip.visualTracks.size()) return &clip.visualTracks[idx].keyframes;
        return nullptr;
    }
    if (kind == "mount") {
        if (idx < clip.mounts.size()) return &clip.mounts[idx].keyframes;
        return nullptr;
    }
    if (kind == "audio") {
        if (idx < clip.audios.size()) return &clip.audios[idx].keyframes;
        return nullptr;
    }
    return nullptr;
}

std::string DetectSlicePatternFromNames(const std::vector<std::string>& names) {
    if (names.size() < 2u) return {};
    struct Seg {
        bool isNum = false;
        std::string text;
        std::size_t width = 0u;
    };
    auto tokenize = [](const std::string& s) {
        std::vector<Seg> segs;
        for (std::size_t i = 0u; i < s.size(); ) {
            const bool dig = std::isdigit(static_cast<unsigned char>(s[i])) != 0;
            const std::size_t start = i;
            while (i < s.size() && ((std::isdigit(static_cast<unsigned char>(s[i])) != 0) == dig)) ++i;
            Seg sg{};
            sg.isNum = dig;
            sg.text = s.substr(start, i - start);
            sg.width = i - start;
            segs.push_back(std::move(sg));
        }
        return segs;
    };
    const auto baseSegs = tokenize(names.front());
    std::vector<std::vector<Seg>> allSegs;
    allSegs.reserve(names.size());
    for (const auto& nm : names) {
        auto segs = tokenize(nm);
        if (segs.size() != baseSegs.size()) return {};
        for (std::size_t k = 0u; k < segs.size(); ++k) {
            if (segs[k].isNum != baseSegs[k].isNum) return {};
            if (!segs[k].isNum && segs[k].text != baseSegs[k].text) return {};
        }
        allSegs.push_back(std::move(segs));
    }

    std::vector<std::size_t> varyingNumSlots;
    for (std::size_t k = 0u; k < baseSegs.size(); ++k) {
        if (!baseSegs[k].isNum) continue;
        bool varies = false;
        for (std::size_t i = 1u; i < allSegs.size(); ++i) {
            if (allSegs[i][k].text != baseSegs[k].text) { varies = true; break; }
        }
        if (varies) varyingNumSlots.push_back(k);
    }
    if (varyingNumSlots.empty()) return {};

    auto makeTok = [&](const char* varName, std::size_t slotIdx) -> std::string {
        const std::size_t minW = baseSegs[slotIdx].width;
        bool allSameWidth = true;
        for (const auto& sg : allSegs) {
            if (sg[slotIdx].width != minW) allSameWidth = false;
        }
        if (allSameWidth && minW >= 2u) {
            return std::string("{") + varName + ":0" + std::to_string(minW) + "}";
        }
        return std::string("{") + varName + "}";
    };

    std::size_t dirSlot = static_cast<std::size_t>(-1);
    std::size_t frameSlot = static_cast<std::size_t>(-1);
    auto hasDirHint = [&](std::size_t slotIdx) -> bool {
        if (slotIdx == 0u || baseSegs[slotIdx - 1u].isNum) return false;
        const std::string low = ToLowerAscii(baseSegs[slotIdx - 1u].text);
        return (!low.empty() && low.back() == 'd') ||
               (low.size() >= 3u && low.compare(low.size() - 3u, 3u, "dir") == 0) ||
               (low.size() >= 4u && low.compare(low.size() - 4u, 4u, "dir_") == 0);
    };
    if (varyingNumSlots.size() == 1u) {
        const std::size_t s0 = varyingNumSlots[0];
        if (hasDirHint(s0)) dirSlot = s0;
        else frameSlot = s0;
        // Also promote any constant numeric slot with an explicit dir hint (e.g. walk_d00_f00..f02 -> walk_d{dir:02}_f{frame:02})
        if (dirSlot == static_cast<std::size_t>(-1)) {
            for (std::size_t k = 0u; k < baseSegs.size(); ++k) {
                if (k != frameSlot && baseSegs[k].isNum && hasDirHint(k)) {
                    dirSlot = k;
                    break;
                }
            }
        }
    } else {
        for (const std::size_t s : varyingNumSlots) {
            if (dirSlot == static_cast<std::size_t>(-1) && hasDirHint(s)) dirSlot = s;
            else if (frameSlot == static_cast<std::size_t>(-1)) frameSlot = s;
        }
        if (dirSlot == static_cast<std::size_t>(-1)) {
            dirSlot = varyingNumSlots.back();
            frameSlot = varyingNumSlots.front();
        }
    }

    std::string out;
    for (std::size_t k = 0u; k < baseSegs.size(); ++k) {
        if (k == frameSlot) out += makeTok("frame", k);
        else if (k == dirSlot) out += makeTok("dir", k);
        else out += baseSegs[k].text;
    }
    return out;
}

} // namespace

// ============================================================================
// Document Lifecycle & Runtime Synchronization
// ============================================================================

bool MotionAuthoringController::CreateBlankAnim2dDocument(
    std::string_view actorName,
    float pixelsPerUnit,
    float defaultFps,
    std::string* outError) {
    Unload();

    auto asset = std::make_shared<Anim2DControllerAsset>();
    asset->formatVersion = kAnim2DFormatVersion;
    asset->name = actorName.empty() ? std::string("NewActor2D") : std::string(actorName);
    asset->defaultState = "Idle";
    asset->defaultSlot = "body";
    asset->pixelsPerUnit = std::max(1.0f, pixelsPerUnit);
    asset->defaultFps = std::max(1.0f, defaultFps);

    Anim2DSlotDef defSlot{};
    defSlot.name = "body";
    defSlot.lit2D = true;
    asset->slots.push_back(std::move(defSlot));

    Anim2DClipDef idle{};
    idle.name = "Idle";
    idle.defaultSlot = "body";
    idle.dirMode = Anim2DDirectionMode::Single;
    idle.loopMode = Anim2DLoopMode::Loop;
    idle.fps = asset->defaultFps;

    Anim2DVisualTrackDef bodyTrack{};
    bodyTrack.name = "Body";
    bodyTrack.slotName = "body";
    bodyTrack.sortingOrderOffset = 0;
    Anim2DVisualFrameDef f0{};
    f0.startTimeSec = 0.0f;
    f0.durationSec = 1.0f / asset->defaultFps;
    bodyTrack.frames.push_back(std::move(f0));
    idle.visualTracks.push_back(std::move(bodyTrack));
    asset->clips.push_back(std::move(idle));

    Anim2DSmLayerDef baseLayer{};
    baseLayer.name = "Base";
    baseLayer.entryState = "Idle";
    baseLayer.defaultWeight = 1.0f;
    baseLayer.enabled = true;
    baseLayer.blendMode = Anim2DLayerBlendMode::Override;

    Anim2DSmStateDef stEntry{};
    stEntry.name = "Entry";
    stEntry.kind = Anim2DSmStateKind::Entry;
    stEntry.editorX = 40.0f;
    stEntry.editorY = 120.0f;
    baseLayer.states.push_back(std::move(stEntry));

    Anim2DSmStateDef stIdle{};
    stIdle.name = "Idle";
    stIdle.kind = Anim2DSmStateKind::Clip;
    stIdle.clipName = "Idle";
    stIdle.editorX = 180.0f;
    stIdle.editorY = 120.0f;
    baseLayer.states.push_back(std::move(stIdle));
    asset->layers.push_back(std::move(baseLayer));

    Anim2DSmLayerDef overlayLayer{};
    overlayLayer.name = "Overlay";
    overlayLayer.entryState = "Empty";
    overlayLayer.defaultWeight = 1.0f;
    overlayLayer.enabled = false;
    overlayLayer.blendMode = Anim2DLayerBlendMode::Override;

    Anim2DSmStateDef stAny{};
    stAny.name = "AnyState";
    stAny.kind = Anim2DSmStateKind::AnyState;
    stAny.editorX = 40.0f;
    stAny.editorY = 60.0f;
    overlayLayer.states.push_back(std::move(stAny));

    Anim2DSmStateDef stEmpty{};
    stEmpty.name = "Empty";
    stEmpty.kind = Anim2DSmStateKind::Empty;
    stEmpty.editorX = 180.0f;
    stEmpty.editorY = 120.0f;
    overlayLayer.states.push_back(std::move(stEmpty));
    asset->layers.push_back(std::move(overlayLayer));

    asset->RebuildLookup();

    anim2dAsset_ = std::move(asset);
    activeFormat_ = MotionDocumentFormat::Anim2D;
    loaded_ = true;
    playing_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLayerIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    selectedNodeIdx_ = 0u;
    selectedStateIdx_ = 0u;
    anim2dDir32_ = 16;
    anim2dPreviewSkin_.clear();
    anim2dPatchRevision_ = 1u;
    Anim2dRebuildRuntime();
    if (outError) outError->clear();
    return true;
}

bool MotionAuthoringController::SaveAnim2dFile(
    const std::filesystem::path& path,
    std::string* outError) {
    if (!loaded_ || activeFormat_ != MotionDocumentFormat::Anim2D || !anim2dAsset_) {
        if (outError) *outError = "No .anim2d document is currently loaded.";
        return false;
    }
    const std::filesystem::path target = path.empty() ? activeFilePath_ : path;
    if (target.empty()) {
        if (outError) *outError = "Target .anim2d path is empty.";
        return false;
    }
    if (!anim2dAsset_->SaveToFile(target, outError)) {
        return false;
    }
    activeFilePath_ = target;
    return true;
}

bool MotionAuthoringController::LoadAnim2dFile(
    const std::filesystem::path& path,
    std::string* outError) {
    auto asset = std::make_shared<Anim2DControllerAsset>();
    if (!Anim2DControllerAsset::LoadFromFile(path, *asset, outError)) {
        return false;
    }
    Unload();
    anim2dAsset_ = std::move(asset);
    activeFormat_ = MotionDocumentFormat::Anim2D;
    activeFilePath_ = path;
    loaded_ = true;
    playing_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLayerIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    selectedNodeIdx_ = 0u;
    selectedStateIdx_ = (!anim2dAsset_->layers.empty() && !anim2dAsset_->layers[0].states.empty())
        ? 0u
        : MOTION_EDITOR_INVALID_INDEX;
    anim2dDir32_ = 16;
    anim2dPreviewSkin_ = anim2dAsset_->defaultSkin;
    anim2dPatchRevision_ = 1u;
    Anim2dRebuildRuntime();
    if (outError) outError->clear();
    return true;
}

bool MotionAuthoringController::LoadAnim2dText(
    std::string_view text,
    std::string* outError) {
    auto asset = std::make_shared<Anim2DControllerAsset>();
    if (!Anim2DControllerAsset::ParseFromText(text, *asset, outError)) {
        return false;
    }
    Unload();
    anim2dAsset_ = std::move(asset);
    activeFormat_ = MotionDocumentFormat::Anim2D;
    loaded_ = true;
    playing_ = false;
    currentTimeSec_ = 0.0f;
    activeClipIdx_ = 0u;
    activeLayerIdx_ = 0u;
    activeLocalTrackIdx_ = 0u;
    selectedNodeIdx_ = 0u;
    selectedStateIdx_ = (!anim2dAsset_->layers.empty() && !anim2dAsset_->layers[0].states.empty())
        ? 0u
        : MOTION_EDITOR_INVALID_INDEX;
    anim2dDir32_ = 16;
    anim2dPreviewSkin_ = anim2dAsset_->defaultSkin;
    anim2dPatchRevision_ = 1u;
    Anim2dRebuildRuntime();
    if (outError) outError->clear();
    return true;
}

const Anim2DEvaluatedPose* MotionAuthoringController::GetAnim2DEvaluatedPose() const noexcept {
    if (!IsAnim2d() || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return nullptr;
    return anim2dRuntime_->GetEvaluatedPose(anim2dInstance_);
}

bool MotionAuthoringController::SetAnim2DDirectionIndex(std::int32_t dir32) {
    if (!IsAnim2d()) return false;
    anim2dDir32_ = ((dir32 % 32) + 32) % 32;
    if (anim2dRuntime_ && anim2dInstance_.IsValid()) {
        (void)anim2dRuntime_->SetDirectionIndex(anim2dInstance_, anim2dDir32_);
        if (anim2dAsset_ && activeClipIdx_ < anim2dAsset_->clips.size()) {
            (void)anim2dRuntime_->EvaluateClipAt(anim2dInstance_, activeClipIdx_, currentTimeSec_);
        }
    }
    ++anim2dPatchRevision_;
    return true;
}

bool MotionAuthoringController::SetPreviewSkinAnim2D(std::string_view skinName) {
    if (!IsAnim2d() || !anim2dAsset_) return false;
    anim2dPreviewSkin_ = std::string(skinName);
    if (anim2dRuntime_ && anim2dInstance_.IsValid()) {
        (void)anim2dRuntime_->SetSkin(anim2dInstance_, anim2dPreviewSkin_);
        if (activeClipIdx_ < anim2dAsset_->clips.size()) {
            (void)anim2dRuntime_->EvaluateClipAt(anim2dInstance_, activeClipIdx_, currentTimeSec_);
        }
    }
    ++anim2dPatchRevision_;
    return true;
}

bool MotionAuthoringController::Anim2dRestoreAsset(
    std::shared_ptr<const Anim2DControllerAsset> assetSnapshot) {
    if (!assetSnapshot) return false;
    auto copy = std::make_shared<Anim2DControllerAsset>(*assetSnapshot);
    copy->RebuildLookup();
    anim2dAsset_ = std::move(copy);
    ++anim2dPatchRevision_;
    Anim2dRebuildRuntime();
    ClampSelectionAndIndices();
    return true;
}

bool MotionAuthoringController::Anim2dCommitAsset(
    std::string description,
    Anim2DControllerAsset nextAsset,
    std::shared_ptr<const Anim2DControllerAsset> beforeAsset,
    std::string mergeKey) {
    if (!IsAnim2d()) return false;
    nextAsset.RebuildLookup();
    if (liveDragActive_) {
        anim2dAsset_ = std::make_shared<Anim2DControllerAsset>(std::move(nextAsset));
        ++anim2dPatchRevision_;
        Anim2dRebuildRuntime();
        return true;
    }
    auto beforeSnap = beforeAsset
        ? std::move(beforeAsset)
        : (anim2dAsset_ ? std::make_shared<const Anim2DControllerAsset>(*anim2dAsset_) : nullptr);
    auto afterSnap = std::make_shared<const Anim2DControllerAsset>(std::move(nextAsset));

    auto cmd = std::make_unique<Anim2dAssetSnapshotCommand>(
        std::move(description),
        std::move(mergeKey),
        std::move(beforeSnap),
        std::move(afterSnap),
        [this](std::shared_ptr<const Anim2DControllerAsset> snap) {
            return Anim2dRestoreAsset(std::move(snap));
        });
    return transactionBus_.Commit(std::move(cmd));
}

void MotionAuthoringController::Anim2dRebuildRuntime() {
    if (!anim2dAsset_) return;
    if (!anim2dRuntime_) {
        anim2dRuntime_ = std::make_unique<Anim2DRuntime>();
    }
    if (anim2dInstance_.IsValid() && anim2dRuntime_->IsAlive(anim2dInstance_)) {
        (void)anim2dRuntime_->SwapAsset(anim2dInstance_, anim2dAsset_);
    } else {
        anim2dInstance_ = anim2dRuntime_->CreateInstance(anim2dAsset_);
    }
    if (anim2dInstance_.IsValid()) {
        (void)anim2dRuntime_->SetDirectionIndex(anim2dInstance_, anim2dDir32_);
        (void)anim2dRuntime_->SetSpeed(anim2dInstance_, speed_);
        (void)anim2dRuntime_->SetPaused(anim2dInstance_, !playing_);
        if (!anim2dPreviewSkin_.empty()) {
            (void)anim2dRuntime_->SetSkin(anim2dInstance_, anim2dPreviewSkin_);
        }
        if (activeClipIdx_ < anim2dAsset_->clips.size()) {
            (void)anim2dRuntime_->EvaluateClipAt(anim2dInstance_, activeClipIdx_, currentTimeSec_);
        }
    }
}

bool MotionAuthoringController::Anim2dStep(
    float dtSec,
    std::vector<MotionEventKeyView>* outFiredEvents) {
    if (outFiredEvents) outFiredEvents->clear();
    if (!loaded_ || !anim2dAsset_ || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return false;
    if (!playing_ || dtSec <= 0.0f) return false;

    const float adv = dtSec * std::max(0.01f, speed_);
    if (scrubPoseActive_ && activeClipIdx_ < anim2dAsset_->clips.size()) {
        const auto& clip = anim2dAsset_->clips[activeClipIdx_];
        const float fullDur = std::max(0.01f, clip.cachedDurationSec);
        const bool useWorkArea = anim2dWorkArea_.enabled && (anim2dWorkArea_.endSec > anim2dWorkArea_.startSec + 0.01f);
        const float rangeStart = useWorkArea ? std::clamp(anim2dWorkArea_.startSec, 0.0f, fullDur) : 0.0f;
        const float rangeEnd = useWorkArea ? std::clamp(anim2dWorkArea_.endSec, rangeStart + 0.01f, fullDur) : fullDur;
        const float dur = std::max(0.01f, rangeEnd - rangeStart);
        const float prevT = currentTimeSec_;
        float nextT = prevT + adv;
        bool wrapped = false;
        bool reversePingPong = false;
        if (clip.loopMode == Anim2DLoopMode::Loop || useWorkArea) {
            float rel = (anim2dScrubRawTimeSec_ - rangeStart) + adv;
            rel = std::fmod(rel, dur);
            if (rel < 0.0f) rel += dur;
            anim2dScrubRawTimeSec_ = rangeStart + rel;
            nextT = anim2dScrubRawTimeSec_;
            wrapped = (prevT + adv >= rangeEnd) || (nextT < prevT);
        } else if (clip.loopMode == Anim2DLoopMode::PingPong) {
            const float cycle = dur * 2.0f;
            anim2dScrubRawTimeSec_ = std::fmod(anim2dScrubRawTimeSec_ + adv, cycle);
            if (anim2dScrubRawTimeSec_ < 0.0f) anim2dScrubRawTimeSec_ += cycle;
            nextT = (anim2dScrubRawTimeSec_ <= dur) ? anim2dScrubRawTimeSec_ : (cycle - anim2dScrubRawTimeSec_);
            reversePingPong = (nextT < prevT);
        } else {
            anim2dScrubRawTimeSec_ = std::min(dur, anim2dScrubRawTimeSec_ + adv);
            nextT = anim2dScrubRawTimeSec_;
            if (nextT >= dur) {
                playing_ = false;
            }
        }
        currentTimeSec_ = nextT;
        scrubTimeSec_ = nextT;
        (void)anim2dRuntime_->EvaluateClipAt(anim2dInstance_, activeClipIdx_, nextT);
        auto hitTime = [&](float tEv) -> bool {
            if (reversePingPong) return (tEv < prevT && tEv >= nextT);
            if (wrapped) return (tEv > prevT || tEv <= nextT);
            return (tEv > prevT && tEv <= nextT);
        };
        for (const auto& aud : clip.audios) {
            if (!aud.visible || aud.audioPath.empty()) continue;
            if (hitTime(aud.timeSec)) {
                aero_engine::anim2d::Anim2DFiredAudio fa{};
                fa.source = anim2dInstance_;
                fa.name = aud.name;
                fa.audioPath = aud.audioPath;
                fa.timeSec = aud.timeSec;
                fa.volume = aud.volume;
                fa.pitch = aud.pitch;
                anim2dPendingPreviewAudios_.push_back(std::move(fa));
            }
        }
        if (outFiredEvents) {
            for (std::uint32_t ei = 0u; ei < static_cast<std::uint32_t>(clip.events.size()); ++ei) {
                const auto& ev = clip.events[ei];
                if (!ev.visible) continue;
                if (hitTime(ev.timeSec)) {
                    MotionEventKeyView v{};
                    v.localIndex = ei;
                    v.timeSec = ev.timeSec;
                    v.intArg = ev.intArg;
                    v.floatArg = ev.floatArg;
                    v.name = ev.name;
                    v.stringArg = ev.stringArg;
                    outFiredEvents->push_back(std::move(v));
                }
            }
        }
        return true;
    }

    (void)anim2dRuntime_->SetPaused(anim2dInstance_, false);
    (void)anim2dRuntime_->SetSpeed(anim2dInstance_, speed_);
    anim2dRuntime_->ClearEvents();
    anim2dRuntime_->ClearAudios();
    (void)anim2dRuntime_->StepDeterministic(dtSec);
    if (anim2dRuntime_->AudioCount() > 0u && anim2dRuntime_->AudiosData() != nullptr) {
        const std::size_t an = anim2dRuntime_->AudioCount();
        const auto* ad = anim2dRuntime_->AudiosData();
        for (std::size_t ai = 0u; ai < an; ++ai) {
            anim2dPendingPreviewAudios_.push_back(ad[ai]);
        }
    }
    if (const auto* pose = anim2dRuntime_->GetEvaluatedPose(anim2dInstance_)) {
        currentTimeSec_ = pose->clipTimeSec;
        if (pose->clipIndex < anim2dAsset_->clips.size()) {
            activeClipIdx_ = pose->clipIndex;
        }
    }
    if (outFiredEvents) {
        const std::size_t n = anim2dRuntime_->EventCount();
        const auto* data = anim2dRuntime_->EventsData();
        for (std::size_t i = 0u; i < n; ++i) {
            MotionEventKeyView v{};
            v.localIndex = static_cast<std::uint32_t>(i);
            v.timeSec = data[i].timeSec;
            v.intArg = data[i].intArg;
            v.floatArg = data[i].floatArg;
            v.name = data[i].name;
            v.stringArg = data[i].stringArg;
            outFiredEvents->push_back(std::move(v));
        }
    }
    return true;
}

bool MotionAuthoringController::Anim2dScrubClip(std::uint32_t clipIdx, float timeSec) {
    if (!loaded_ || !anim2dAsset_ || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return false;
    if (clipIdx >= anim2dAsset_->clips.size()) return false;
    activeClipIdx_ = clipIdx;
    const float dur = std::max(0.01f, anim2dAsset_->clips[clipIdx].cachedDurationSec);
    const float clamped = std::clamp(timeSec, 0.0f, dur);
    currentTimeSec_ = clamped;
    scrubClipIdx_ = clipIdx;
    scrubTimeSec_ = clamped;
    anim2dScrubRawTimeSec_ = clamped;
    scrubPoseActive_ = true;
    return anim2dRuntime_->EvaluateClipAt(anim2dInstance_, clipIdx, clamped);
}

bool MotionAuthoringController::Anim2dSelectClip(std::uint32_t clipIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    activeClipIdx_ = clipIdx;
    currentTimeSec_ = 0.0f;
    scrubClipIdx_ = clipIdx;
    scrubTimeSec_ = 0.0f;
    scrubPoseActive_ = true;
    if (anim2dRuntime_ && anim2dInstance_.IsValid()) {
        (void)anim2dRuntime_->EvaluateClipAt(anim2dInstance_, clipIdx, 0.0f);
    }
    return true;
}

bool MotionAuthoringController::Anim2dSetInputFloat(std::uint32_t inputIdx, float value) {
    if (!loaded_ || !anim2dAsset_ || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return false;
    if (inputIdx >= anim2dAsset_->params.size()) return false;
    return Anim2dSetInputFloatByName(anim2dAsset_->params[inputIdx].name, value);
}

bool MotionAuthoringController::Anim2dSetInputFloatByName(std::string_view name, float value) {
    if (!loaded_ || !anim2dAsset_ || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return false;
    const std::uint32_t idx = anim2dAsset_->FindParamIndex(name);
    if (idx == kInvalidIndex) return false;
    const auto& p = anim2dAsset_->params[idx];
    switch (p.kind) {
        case Anim2DParamKind::Int:
            return anim2dRuntime_->SetInt(anim2dInstance_, name, static_cast<std::int32_t>(std::lround(value)));
        case Anim2DParamKind::Bool:
            return anim2dRuntime_->SetBool(anim2dInstance_, name, value >= 0.5f);
        case Anim2DParamKind::Trigger:
            return value >= 0.5f ? anim2dRuntime_->FireTrigger(anim2dInstance_, name) : true;
        case Anim2DParamKind::Float:
        default:
            return anim2dRuntime_->SetFloat(anim2dInstance_, name, value);
    }
}

bool MotionAuthoringController::Anim2dFireTrigger(std::uint32_t inputIdx) {
    if (!loaded_ || !anim2dAsset_ || inputIdx >= anim2dAsset_->params.size()) return false;
    return Anim2dFireTriggerByName(anim2dAsset_->params[inputIdx].name);
}

bool MotionAuthoringController::Anim2dFireTriggerByName(std::string_view name) {
    if (!loaded_ || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return false;
    scrubPoseActive_ = false;
    return anim2dRuntime_->FireTrigger(anim2dInstance_, name);
}

bool MotionAuthoringController::Anim2dForceStateTransition(std::uint32_t layerIdx, std::uint32_t targetStateIdx) {
    if (!loaded_ || !anim2dAsset_ || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return false;
    if (layerIdx >= anim2dAsset_->layers.size()) return false;
    const auto& lay = anim2dAsset_->layers[layerIdx];
    if (targetStateIdx >= lay.states.size()) return false;
    scrubPoseActive_ = false;
    return anim2dRuntime_->PlayLayerState(anim2dInstance_, layerIdx, lay.states[targetStateIdx].name, 0.0f);
}

// ============================================================================
// Readback Queries (Unified Motion Interface for Anim2D v3)
// ============================================================================

MotionSummaryView MotionAuthoringController::Anim2dGetSummary() const {
    MotionSummaryView s{};
    if (!anim2dAsset_) return s;
    s.artboardCount = 1u;
    s.clipCount = static_cast<std::uint32_t>(anim2dAsset_->clips.size());
    s.stateMachineCount = anim2dAsset_->layers.empty() ? 0u : 1u;
    s.layerCount = static_cast<std::uint32_t>(anim2dAsset_->layers.size());
    s.inputCount = static_cast<std::uint32_t>(anim2dAsset_->params.size());
    s.patchRevision = anim2dPatchRevision_;
    if (activeClipIdx_ < anim2dAsset_->clips.size()) {
        const auto& c = anim2dAsset_->clips[activeClipIdx_];
        s.nodeCount = 1u + static_cast<std::uint32_t>(c.mounts.size());
        s.trackCount = static_cast<std::uint32_t>(c.visualTracks.size() + c.mounts.size() + c.audios.size());
        s.eventCount = static_cast<std::uint32_t>(c.events.size());
        for (const auto& vt : c.visualTracks) s.keyframeCount += static_cast<std::uint32_t>(vt.keyframes.size());
        for (const auto& m : c.mounts) {
            s.keyframeCount += static_cast<std::uint32_t>(m.keyframes.size());
            if (m.kind != Anim2DMountKind::AnchorPoint) ++s.colliderCount;
        }
        for (const auto& au : c.audios) s.keyframeCount += static_cast<std::uint32_t>(au.keyframes.size());
    }
    return s;
}

std::vector<MotionNodeView> MotionAuthoringController::Anim2dGetNodes() const {
    std::vector<MotionNodeView> out;
    if (!anim2dAsset_) return out;
    MotionNodeView root{};
    root.index = 0u;
    root.parentIndex = MOTION_EDITOR_INVALID_INDEX;
    root.kind = 0u;
    root.x = 256.0f;
    root.y = 256.0f;
    root.name = anim2dAsset_->name.empty() ? "Actor2D" : anim2dAsset_->name;
    out.push_back(std::move(root));

    if (activeClipIdx_ < anim2dAsset_->clips.size()) {
        const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);
        const auto& mounts = anim2dAsset_->clips[activeClipIdx_].mounts;
        for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(mounts.size()); ++i) {
            const auto& m = mounts[i];
            MotionNodeView n{};
            n.index = 1u + i;
            n.parentIndex = 0u;
            n.kind = (m.kind == Anim2DMountKind::AnchorPoint) ? 1u : 3u;
            n.hidden = !m.visible;
            n.x = 256.0f + m.x * ppu;
            n.y = 256.0f - m.y * ppu;
            n.rotationRad = -m.rotationDeg * kDegToRad;
            n.name = m.name;
            out.push_back(std::move(n));
        }
    }
    return out;
}

std::vector<motion_editor_node_pose_t> MotionAuthoringController::Anim2dGetEvaluatedNodes() const {
    std::vector<motion_editor_node_pose_t> out;
    const auto nodes = Anim2dGetNodes();
    out.reserve(nodes.size());
    const float ppu = anim2dAsset_ ? std::max(1.0f, anim2dAsset_->pixelsPerUnit) : 32.0f;
    const auto* pose = GetAnim2DEvaluatedPose();
    for (const auto& n : nodes) {
        motion_editor_node_pose_t p{};
        p.node_index = n.index;
        p.x = n.x;
        p.y = n.y;
        p.rotation_rad = n.rotationRad;
        p.scale_x = n.scaleX;
        p.scale_y = n.scaleY;
        p.opacity = n.hidden ? 0.0f : 1.0f;
        p.hidden = n.hidden ? 1u : 0u;
        if (pose && n.index > 0u) {
            for (const auto& sk : pose->sockets) {
                if (sk.name == n.name) {
                    p.x = 256.0f + sk.localX * ppu;
                    p.y = 256.0f - sk.localY * ppu;
                    p.rotation_rad = -sk.rotationDeg * kDegToRad;
                    p.scale_x = sk.scaleX;
                    p.scale_y = sk.scaleY;
                    p.hidden = sk.visible ? 0u : 1u;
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
    if (!anim2dAsset_) return out;
    out.reserve(anim2dAsset_->clips.size());
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(anim2dAsset_->clips.size()); ++i) {
        const auto& c = anim2dAsset_->clips[i];
        MotionClipView v{};
        v.index = i;
        v.durationSec = std::max(0.05f, c.cachedDurationSec);
        v.fps = std::max(1.0f, c.fps);
        v.loopMode = static_cast<std::uint8_t>(c.loopMode);
        v.trackCount = static_cast<std::uint32_t>(c.visualTracks.size() + c.mounts.size() + c.audios.size());
        v.eventCount = static_cast<std::uint32_t>(c.events.size());
        v.name = c.name;
        v.groupName = c.groupName;
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionSpriteFrameView> MotionAuthoringController::Anim2dGetSpriteFrames() const {
    std::vector<MotionSpriteFrameView> out;
    if (!anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return out;
    const auto& clip = anim2dAsset_->clips[activeClipIdx_];
    if (clip.visualTracks.empty()) return out;
    const auto& vt0 = clip.visualTracks[0];
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(vt0.frames.size()); ++i) {
        const auto& vf = vt0.frames[i];
        MotionSpriteFrameView sf{};
        sf.index = i;
        sf.ownerNodeIndex = 0u;
        sf.pivotX = vf.pivotX;
        sf.pivotY = vf.pivotY;
        sf.flipFlags = (vf.flipX ? 1u : 0u) | (vf.flipY ? 2u : 0u);
        sf.textureUri = vf.texturePath;
        sf.sliceName = vf.sliceName;
        out.push_back(std::move(sf));
    }
    return out;
}

std::uint32_t MotionAuthoringController::Anim2dFrameIndexAtTime(
    std::uint32_t clipIdx,
    float timeSec,
    std::uint32_t vtIdx) const {
    if (!anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return 0u;
    const auto& clip = anim2dAsset_->clips[clipIdx];
    if (vtIdx >= clip.visualTracks.size()) return 0u;
    const auto& frames = clip.visualTracks[vtIdx].frames;
    if (frames.empty()) return 0u;
    const float t = std::max(0.0f, timeSec);
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(frames.size()); ++i) {
        const float start = frames[i].startTimeSec;
        const float end = start + std::max(0.01f, frames[i].durationSec);
        if (t >= start && t < end) return i;
    }
    return static_cast<std::uint32_t>(frames.size() - 1u);
}

float MotionAuthoringController::Anim2dFrameStartTime(
    std::uint32_t clipIdx,
    std::uint32_t frameIdx,
    std::uint32_t vtIdx) const {
    if (!anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return 0.0f;
    const auto& clip = anim2dAsset_->clips[clipIdx];
    if (vtIdx >= clip.visualTracks.size()) return 0.0f;
    const auto& frames = clip.visualTracks[vtIdx].frames;
    if (frameIdx >= frames.size()) return 0.0f;
    return frames[frameIdx].startTimeSec;
}

std::uint32_t MotionAuthoringController::Anim2dCurrentDirSlot(std::uint32_t clipIdx) const {
    if (!anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return 0u;
    const auto& clip = anim2dAsset_->clips[clipIdx];
    const std::uint32_t expected = Anim2DControllerAsset::ExpectedDirSlotCount(clip.dirMode);
    std::uint32_t slotIdx = 0u;
    bool mirrorX = false;
    Anim2DControllerAsset::MapDir32ToSlot(clip.dirMode, anim2dDir32_, expected, slotIdx, mirrorX);
    return slotIdx;
}

bool MotionAuthoringController::Anim2dIsCurrentDirMirrored(std::uint32_t clipIdx) const {
    if (!anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    const auto& clip = anim2dAsset_->clips[clipIdx];
    const std::uint32_t expected = Anim2DControllerAsset::ExpectedDirSlotCount(clip.dirMode);
    std::uint32_t slotIdx = 0u;
    bool mirrorX = false;
    Anim2DControllerAsset::MapDir32ToSlot(clip.dirMode, anim2dDir32_, expected, slotIdx, mirrorX);
    return mirrorX;
}

std::vector<MotionTrackView> MotionAuthoringController::Anim2dGetClipTracks(std::uint32_t clipIdx) const {
    std::vector<MotionTrackView> out;
    if (!anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return out;
    const auto& clip = anim2dAsset_->clips[clipIdx];
    std::uint32_t idx = 0u;
    for (const auto& vt : clip.visualTracks) {
        MotionTrackView t{};
        t.globalIndex = idx;
        t.localIndex = idx;
        t.targetNodeIndex = 0u;
        t.targetNodeName = vt.name;
        t.propTarget = static_cast<std::uint16_t>(aero::motion::MotionPropTarget::SlotAttachment);
        t.propTargetName = "Visual";
        t.keyframeCount = static_cast<std::uint32_t>(vt.keyframes.size());
        out.push_back(std::move(t));
        ++idx;
    }
    for (std::uint32_t mi = 0u; mi < static_cast<std::uint32_t>(clip.mounts.size()); ++mi) {
        const auto& m = clip.mounts[mi];
        MotionTrackView t{};
        t.globalIndex = idx;
        t.localIndex = idx;
        t.targetNodeIndex = 1u + mi;
        t.targetNodeName = m.name;
        t.propTarget = static_cast<std::uint16_t>(aero::motion::MotionPropTarget::X);
        t.propTargetName = MountKindToString(m.kind);
        t.keyframeCount = static_cast<std::uint32_t>(m.keyframes.size());
        out.push_back(std::move(t));
        ++idx;
    }
    for (const auto& au : clip.audios) {
        MotionTrackView t{};
        t.globalIndex = idx;
        t.localIndex = idx;
        t.targetNodeIndex = 0u;
        t.targetNodeName = au.name;
        t.propTarget = static_cast<std::uint16_t>(aero::motion::MotionPropTarget::Opacity);
        t.propTargetName = "Audio";
        t.keyframeCount = static_cast<std::uint32_t>(au.keyframes.size());
        out.push_back(std::move(t));
        ++idx;
    }
    return out;
}

std::vector<MotionKeyframeView> MotionAuthoringController::Anim2dGetTrackKeyframes(std::uint32_t trackGlobalIdx) const {
    std::vector<MotionKeyframeView> out;
    if (!anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return out;
    const auto& clip = anim2dAsset_->clips[activeClipIdx_];
    const std::vector<Anim2DTrackKeyframe>* src = nullptr;
    if (trackGlobalIdx < clip.visualTracks.size()) {
        src = &clip.visualTracks[trackGlobalIdx].keyframes;
    } else if (trackGlobalIdx < clip.visualTracks.size() + clip.mounts.size()) {
        src = &clip.mounts[trackGlobalIdx - clip.visualTracks.size()].keyframes;
    } else if (trackGlobalIdx < clip.visualTracks.size() + clip.mounts.size() + clip.audios.size()) {
        src = &clip.audios[trackGlobalIdx - clip.visualTracks.size() - clip.mounts.size()].keyframes;
    }
    if (!src) return out;
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(src->size()); ++i) {
        const auto& k = (*src)[i];
        MotionKeyframeView kv{};
        kv.globalIndex = i;
        kv.localIndex = i;
        kv.timeSec = k.timeSec;
        kv.scalarValue = k.x;
        kv.interpKind = static_cast<std::uint8_t>(k.interp);
        out.push_back(kv);
    }
    return out;
}

std::vector<MotionEventKeyView> MotionAuthoringController::Anim2dGetClipEventKeys(std::uint32_t clipIdx) const {
    std::vector<MotionEventKeyView> out;
    if (!anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return out;
    const auto& events = anim2dAsset_->clips[clipIdx].events;
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(events.size()); ++i) {
        const auto& ev = events[i];
        MotionEventKeyView v{};
        v.localIndex = i;
        v.timeSec = ev.timeSec;
        v.intArg = ev.intArg;
        v.floatArg = ev.floatArg;
        v.name = ev.name;
        v.stringArg = ev.stringArg;
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionInputView> MotionAuthoringController::Anim2dGetInputs() const {
    std::vector<MotionInputView> out;
    if (!anim2dAsset_) return out;
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(anim2dAsset_->params.size()); ++i) {
        const auto& p = anim2dAsset_->params[i];
        MotionInputView v{};
        v.index = i;
        v.kind = static_cast<std::uint8_t>(p.kind);
        v.defaultValue = p.defaultValue;
        v.currentValue = (anim2dRuntime_ && anim2dInstance_.IsValid())
            ? anim2dRuntime_->GetParamValue(anim2dInstance_, p.name, p.defaultValue)
            : p.defaultValue;
        v.name = p.name;
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionColliderView> MotionAuthoringController::Anim2dGetColliders() const {
    std::vector<MotionColliderView> out;
    if (!anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return out;
    const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);
    const auto& mounts = anim2dAsset_->clips[activeClipIdx_].mounts;
    std::uint32_t idx = 0u;
    for (const auto& m : mounts) {
        if (m.kind == Anim2DMountKind::AnchorPoint) continue;
        MotionColliderView cv{};
        cv.index = idx++;
        cv.boneNodeIndex = 0u;
        cv.boneNodeName = m.attachMountName.empty() ? anim2dAsset_->name : m.attachMountName;
        cv.shape = static_cast<std::uint8_t>(m.shape);
        cv.role = static_cast<std::uint8_t>(m.kind);
        cv.layerMask = m.layerMask;
        cv.offsetX = m.x * ppu;
        cv.offsetY = -m.y * ppu;
        cv.halfW = m.halfW * ppu;
        cv.halfH = m.halfH * ppu;
        cv.rotationRad = -m.rotationDeg * kDegToRad;
        cv.name = m.name;
        out.push_back(std::move(cv));
    }
    return out;
}

std::vector<MotionWorldColliderView> MotionAuthoringController::Anim2dQueryWorldColliders() const {
    std::vector<MotionWorldColliderView> out;
    if (!anim2dAsset_ || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return out;
    const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);
    std::vector<Anim2DWorldCollider> worldCols;
    anim2dRuntime_->CollectWorldColliders(anim2dInstance_, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, worldCols);
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(worldCols.size()); ++i) {
        const auto& wc = worldCols[i];
        MotionWorldColliderView v{};
        v.colliderIndex = i;
        v.boneNodeIndex = 0u;
        v.shape = static_cast<std::uint8_t>(wc.shape);
        v.role = static_cast<std::uint8_t>(wc.role);
        v.layerMask = wc.layerMask;
        v.centerX = 256.0f + wc.centerX * ppu;
        v.centerY = 256.0f - wc.centerY * ppu;
        const float r = -wc.rotationRad;
        const float cs = std::cos(r);
        const float sn = std::sin(r);
        v.axisXX = cs;
        v.axisXY = sn;
        v.axisYX = -sn;
        v.axisYY = cs;
        v.halfW = wc.halfW * ppu;
        v.halfH = wc.halfH * ppu;
        const float ex = std::fabs(cs) * v.halfW + std::fabs(sn) * v.halfH;
        const float ey = std::fabs(sn) * v.halfW + std::fabs(cs) * v.halfH;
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
    if (!anim2dAsset_) return out;
    const auto rt = (anim2dRuntime_ && anim2dInstance_.IsValid())
        ? anim2dRuntime_->QueryLayerStates(anim2dInstance_)
        : std::vector<Anim2DLayerRuntimeState>{};
    for (std::uint32_t li = 0u; li < static_cast<std::uint32_t>(anim2dAsset_->layers.size()); ++li) {
        const auto& lay = anim2dAsset_->layers[li];
        MotionLayerRuntimeView v{};
        v.layerIndex = li;
        v.layerName = lay.name;
        v.layerWeight = lay.defaultWeight;
        v.enabled = lay.enabled;
        v.blendMode = static_cast<std::uint8_t>(lay.blendMode);
        v.trackMask = lay.trackMask;
        if (li < rt.size()) {
            v.currentStateIndex = rt[li].currentStateIndex;
            v.currentStateName = rt[li].currentStateName;
            v.resolvedClipName = rt[li].resolvedClipName;
            v.stateTimeSec = rt[li].stateTimeSec;
            v.stateFinished = rt[li].stateFinished;
        }
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionStateView> MotionAuthoringController::Anim2dGetLayerStates(std::uint32_t layerIdx) const {
    std::vector<MotionStateView> out;
    if (!anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return out;
    const auto& lay = anim2dAsset_->layers[layerIdx];
    for (std::uint32_t si = 0u; si < static_cast<std::uint32_t>(lay.states.size()); ++si) {
        const auto& st = lay.states[si];
        MotionStateView v{};
        v.localIndex = si;
        v.kind = static_cast<std::uint8_t>(st.kind);
        v.clipIndex = (st.compiledClipIdx != kInvalidIndex) ? st.compiledClipIdx : MOTION_EDITOR_INVALID_INDEX;
        v.name = st.name;
        v.isEntry = (st.name == lay.entryState);
        switch (st.kind) {
            case Anim2DSmStateKind::Entry: v.kindLabel = "Entry"; break;
            case Anim2DSmStateKind::AnyState: v.kindLabel = "AnyState"; break;
            case Anim2DSmStateKind::Exit: v.kindLabel = "Exit"; break;
            case Anim2DSmStateKind::BlendSpace1D: v.kindLabel = "BlendSpace1D"; break;
            case Anim2DSmStateKind::BlendSpace2D: v.kindLabel = "BlendSpace2D"; break;
            case Anim2DSmStateKind::SubStateMachine: v.kindLabel = "SubStateMachine"; break;
            case Anim2DSmStateKind::Empty: v.kindLabel = "Empty"; break;
            case Anim2DSmStateKind::Clip:
            default: v.kindLabel = "Clip"; break;
        }
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionTransitionView> MotionAuthoringController::Anim2dGetLayerTransitions(std::uint32_t layerIdx) const {
    std::vector<MotionTransitionView> out;
    if (!anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return out;
    const auto& lay = anim2dAsset_->layers[layerIdx];
    std::uint32_t baseGlobal = 0u;
    for (std::uint32_t l = 0u; l < layerIdx; ++l) {
        baseGlobal += static_cast<std::uint32_t>(anim2dAsset_->layers[l].transitions.size());
    }
    auto findStateIdx = [&](const std::string& name) -> std::uint32_t {
        for (std::uint32_t si = 0u; si < static_cast<std::uint32_t>(lay.states.size()); ++si) {
            if (lay.states[si].name == name) return si;
            if ((name == "*" || name == "AnyState") && lay.states[si].kind == Anim2DSmStateKind::AnyState) return si;
        }
        return MOTION_EDITOR_INVALID_INDEX;
    };
    for (std::uint32_t ti = 0u; ti < static_cast<std::uint32_t>(lay.transitions.size()); ++ti) {
        const auto& tr = lay.transitions[ti];
        MotionTransitionView v{};
        v.globalIndex = baseGlobal + ti;
        v.layerIndex = layerIdx;
        v.fromStateIndex = findStateIdx(tr.fromState);
        v.toStateIndex = findStateIdx(tr.toState);
        v.durationSec = tr.durationSec;
        v.exitTimeNormalized = tr.exitTimeNormalized;
        v.hasExitTime = tr.hasExitTime;
        v.canInterrupt = tr.canInterrupt;
        v.conditionCount = static_cast<std::uint32_t>(tr.conditions.size());
        v.fromStateName = tr.fromState;
        v.toStateName = tr.toState;
        v.label = tr.conditions.empty()
            ? (tr.hasExitTime ? "ExitTime" : "Auto")
            : (tr.conditions[0].op == Anim2DCondOp::WindowActive
                ? ("window(" + tr.conditions[0].paramName + (tr.conditions[0].windowTag.empty() ? "" : ("," + tr.conditions[0].windowTag)) + ")")
                : (tr.conditions[0].paramName + " " + CondOpToString(tr.conditions[0].op)));
        out.push_back(std::move(v));
    }
    return out;
}

std::vector<MotionConditionView> MotionAuthoringController::Anim2dGetTransitionConditions(
    std::uint32_t transitionGlobalIdx) const {
    std::vector<MotionConditionView> out;
    if (!anim2dAsset_) return out;
    std::uint32_t trCursor = 0u;
    std::uint32_t condCursor = 0u;
    for (const auto& lay : anim2dAsset_->layers) {
        for (const auto& tr : lay.transitions) {
            if (trCursor == transitionGlobalIdx) {
                for (std::uint32_t ci = 0u; ci < static_cast<std::uint32_t>(tr.conditions.size()); ++ci) {
                    const auto& c = tr.conditions[ci];
                    MotionConditionView cv{};
                    cv.globalIndex = condCursor + ci;
                    cv.localIndex = ci;
                    cv.transitionGlobalIndex = transitionGlobalIdx;
                    cv.inputIndex = anim2dAsset_->FindParamIndex(c.paramName);
                    cv.op = static_cast<std::uint8_t>(c.op);
                    cv.threshold = c.threshold;
                    cv.inputName = c.paramName;
                    cv.opLabel = CondOpToString(c.op);
                    out.push_back(std::move(cv));
                }
                return out;
            }
            condCursor += static_cast<std::uint32_t>(tr.conditions.size());
            ++trCursor;
        }
    }
    return out;
}

MotionGraphProjection MotionAuthoringController::Anim2dBuildStateMachineGraphView(std::uint32_t layerIdx) const {
    MotionGraphProjection proj{};
    if (!anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return proj;
    const auto& lay = anim2dAsset_->layers[layerIdx];
    proj.stateMachineName = anim2dAsset_->name.empty() ? "Actor2D" : anim2dAsset_->name;
    proj.layerName = anim2dActiveSubSmName_.empty()
        ? lay.name
        : (lay.name + " > " + anim2dActiveSubSmName_);
    proj.layerIndex = layerIdx;

    std::uint32_t activeStateIdx = kInvalidIndex;
    const auto rt = Anim2dQueryLayerStates();
    if (layerIdx < rt.size()) activeStateIdx = rt[layerIdx].currentStateIndex;

    std::string activeScopeEntry = lay.entryState;
    if (!anim2dActiveSubSmName_.empty()) {
        for (const auto& st : lay.states) {
            if (st.name == anim2dActiveSubSmName_ && st.kind == Anim2DSmStateKind::SubStateMachine) {
                activeScopeEntry = st.subSmEntryState;
                break;
            }
        }
    }

    auto stateInScope = [&](const Anim2DSmStateDef& st) -> bool {
        return st.parentSubSmName == anim2dActiveSubSmName_;
    };

    for (std::uint32_t si = 0u; si < static_cast<std::uint32_t>(lay.states.size()); ++si) {
        const auto& st = lay.states[si];
        if (!stateInScope(st)) continue;
        VisualGraphViewNode vn{};
        vn.id = "sm_l" + std::to_string(layerIdx) + "_s" + std::to_string(si);
        vn.title = st.name;
        vn.x = st.editorX;
        vn.y = st.editorY;
        const auto itPos = stateGraphNodePositions_.find(MakeSmNodePosKey(layerIdx, si));
        if (itPos != stateGraphNodePositions_.end()) {
            vn.x = itPos->second.first;
            vn.y = itPos->second.second;
        }
        vn.isInitial = (st.name == activeScopeEntry);
        vn.isActiveRuntime = (si == activeStateIdx);
        switch (st.kind) {
            case Anim2DSmStateKind::Entry: vn.category = "Entry"; break;
            case Anim2DSmStateKind::AnyState: vn.category = "AnyState"; break;
            case Anim2DSmStateKind::Exit: vn.category = "Exit"; break;
            case Anim2DSmStateKind::BlendSpace1D: vn.category = "BlendSpace1D"; break;
            case Anim2DSmStateKind::BlendSpace2D: vn.category = "BlendSpace2D"; break;
            case Anim2DSmStateKind::SubStateMachine: vn.category = "SubStateMachine"; break;
            case Anim2DSmStateKind::Empty: vn.category = "Empty"; break;
            case Anim2DSmStateKind::Clip:
            default: vn.category = "Clip"; break;
        }
        proj.nodes.push_back(std::move(vn));
    }

    bool hasExplicitAnyState = false;
    bool hasAnyStateTransition = false;
    bool hasSubSmExitTransition = false;
    for (const auto& st : lay.states) {
        if (stateInScope(st) && (st.kind == Anim2DSmStateKind::AnyState || st.name == "AnyState")) {
            hasExplicitAnyState = true;
            break;
        }
    }
    for (const auto& tr : lay.transitions) {
        if (tr.fromState == "*" || tr.fromState == "AnyState") hasAnyStateTransition = true;
        if (tr.toState == "@Exit" || tr.toState == "Exit") hasSubSmExitTransition = true;
    }
    const std::string virtualAnyId = "sm_l" + std::to_string(layerIdx) + "_anystate";
    if (anim2dActiveSubSmName_.empty() && hasAnyStateTransition && !hasExplicitAnyState) {
        VisualGraphViewNode anyVn{};
        anyVn.id = virtualAnyId;
        anyVn.title = "AnyState";
        anyVn.x = 120.0f;
        anyVn.y = 280.0f;
        anyVn.category = "AnyState";
        proj.nodes.push_back(std::move(anyVn));
    }
    const std::string virtualExitId = "sm_l" + std::to_string(layerIdx) + "_exit";
    if (!anim2dActiveSubSmName_.empty() && hasSubSmExitTransition) {
        VisualGraphViewNode exVn{};
        exVn.id = virtualExitId;
        exVn.title = "@Exit";
        exVn.x = 520.0f;
        exVn.y = 140.0f;
        exVn.category = "Exit";
        proj.nodes.push_back(std::move(exVn));
    }

    auto findNodeId = [&](const std::string& stName) -> std::string {
        for (std::uint32_t si = 0u; si < static_cast<std::uint32_t>(lay.states.size()); ++si) {
            if (!stateInScope(lay.states[si])) continue;
            if (lay.states[si].name == stName) {
                return "sm_l" + std::to_string(layerIdx) + "_s" + std::to_string(si);
            }
            if ((stName == "*" || stName == "AnyState") && lay.states[si].kind == Anim2DSmStateKind::AnyState) {
                return "sm_l" + std::to_string(layerIdx) + "_s" + std::to_string(si);
            }
        }
        if (anim2dActiveSubSmName_.empty() && (stName == "*" || stName == "AnyState")) {
            return virtualAnyId;
        }
        if (!anim2dActiveSubSmName_.empty() && (stName == "@Exit" || stName == "Exit")) {
            return virtualExitId;
        }
        return {};
    };
    for (const auto& tr : lay.transitions) {
        const std::string fromId = findNodeId(tr.fromState);
        const std::string toId = findNodeId(tr.toState);
        if (fromId.empty() || toId.empty()) continue;
        VisualGraphViewLink vl{};
        vl.fromNodeId = fromId;
        vl.toNodeId = toId;
        vl.isHotRuntime = false;
        vl.label = tr.conditions.empty()
            ? (tr.hasExitTime ? "Exit" : "")
            : (tr.conditions[0].op == Anim2DCondOp::WindowActive
                ? ("window(" + tr.conditions[0].paramName + (tr.conditions[0].windowTag.empty() ? "" : ("," + tr.conditions[0].windowTag)) + ")")
                : (tr.conditions[0].paramName + " " + CondOpToString(tr.conditions[0].op)));
        proj.links.push_back(std::move(vl));
    }
    return proj;
}

bool MotionAuthoringController::Anim2dGetArtboardSize(float& outWidth, float& outHeight) const {
    outWidth = 512.0f;
    outHeight = 512.0f;
    return anim2dAsset_ != nullptr;
}

bool MotionAuthoringController::Anim2dComputeNodeWorldMatrices(
    std::vector<aero::motion::MotionMat2D>& outWorldMats) const {
    outWorldMats.clear();
    const auto evalNodes = Anim2dGetEvaluatedNodes();
    outWorldMats.reserve(evalNodes.size());
    for (const auto& n : evalNodes) {
        aero::motion::MotionMat2D m{};
        const float cs = std::cos(n.rotation_rad);
        const float sn = std::sin(n.rotation_rad);
        m.m00 = cs * n.scale_x;
        m.m01 = -sn * n.scale_y;
        m.m10 = sn * n.scale_x;
        m.m11 = cs * n.scale_y;
        m.tx = n.x;
        m.ty = n.y;
        outWorldMats.push_back(m);
    }
    return !outWorldMats.empty();
}

// ============================================================================
// Generic Node / Mount Live-Drag & Generic Controller Bridge
// ============================================================================

bool MotionAuthoringController::Anim2dPatchNodeRestTransformLive(
    std::uint32_t nodeLocalIdx,
    float x,
    float y,
    float rotationRad,
    float /*scaleX*/,
    float /*scaleY*/,
    bool hidden) {
    if (!loaded_ || !anim2dAsset_ || nodeLocalIdx == 0u) return false;
    if (activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    const std::uint32_t mountIdx = nodeLocalIdx - 1u;
    auto& mounts = anim2dAsset_->clips[activeClipIdx_].mounts;
    if (mountIdx >= mounts.size()) return false;
    auto& m = mounts[mountIdx];
    if (m.locked) return false;

    const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);
    const bool mirrorX = Anim2dIsCurrentDirMirrored(activeClipIdx_);
    const float rawLocalX = (x - 256.0f) / ppu;
    const float rawLocalY = (256.0f - y) / ppu;
    const float rawRotDeg = -rotationRad * kRadToDeg;
    const float unflippedX = (mirrorX && m.inheritFlipX) ? -rawLocalX : rawLocalX;
    const float unflippedRot = (mirrorX && m.inheritFlipX) ? -rawRotDeg : rawRotDeg;

    if (m.byDir) {
        const std::int32_t dirSlot = static_cast<std::int32_t>(Anim2dCurrentDirSlot(activeClipIdx_));
        Anim2DMountDirKey* found = nullptr;
        for (auto& dk : m.dirKeys) {
            if (dk.dirIndex == dirSlot) {
                found = &dk;
                break;
            }
        }
        if (!found) {
            Anim2DMountDirKey dk{};
            dk.dirIndex = dirSlot;
            dk.halfW = m.halfW;
            dk.halfH = m.halfH;
            m.dirKeys.push_back(dk);
            std::sort(m.dirKeys.begin(), m.dirKeys.end(),
                [](const Anim2DMountDirKey& a, const Anim2DMountDirKey& b) { return a.dirIndex < b.dirIndex; });
            for (auto& k : m.dirKeys) {
                if (k.dirIndex == dirSlot) { found = &k; break; }
            }
        }
        if (found) {
            found->x = unflippedX;
            found->y = rawLocalY;
            found->rotationDeg = unflippedRot;
            found->visible = !hidden;
        }
    } else {
        m.x = unflippedX;
        m.y = rawLocalY;
        m.rotationDeg = unflippedRot;
        m.visible = !hidden;
    }
    ++anim2dPatchRevision_;
    Anim2dRebuildRuntime();
    return true;
}

bool MotionAuthoringController::Anim2dAddNode(
    std::string_view name,
    float x,
    float y,
    std::uint32_t* outNodeLocalIdx) {
    if (!loaded_ || !anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);
    Anim2DMountDef m{};
    m.name = name.empty() ? "Anchor" : std::string(name);
    m.kind = Anim2DMountKind::AnchorPoint;
    m.x = (x - 256.0f) / ppu;
    m.y = (256.0f - y) / ppu;
    std::uint32_t mIdx = 0u;
    if (!AddMountAnim2D(activeClipIdx_, m, &mIdx)) return false;
    if (outNodeLocalIdx) *outNodeLocalIdx = 1u + mIdx;
    return true;
}

bool MotionAuthoringController::Anim2dRemoveNode(std::uint32_t nodeLocalIdx) {
    if (!loaded_ || !anim2dAsset_ || nodeLocalIdx == 0u || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    return RemoveMountAnim2D(activeClipIdx_, nodeLocalIdx - 1u);
}

bool MotionAuthoringController::Anim2dRenameNode(std::uint32_t nodeLocalIdx, std::string_view newName) {
    if (!loaded_ || !anim2dAsset_ || newName.empty()) return false;
    auto next = *anim2dAsset_;
    if (nodeLocalIdx == 0u) {
        next.name = std::string(newName);
        return Anim2dCommitAsset("Rename Actor2D", std::move(next));
    }
    if (activeClipIdx_ >= next.clips.size()) return false;
    const std::uint32_t mIdx = nodeLocalIdx - 1u;
    if (mIdx >= next.clips[activeClipIdx_].mounts.size()) return false;
    next.clips[activeClipIdx_].mounts[mIdx].name = std::string(newName);
    return Anim2dCommitAsset("Rename Mount", std::move(next));
}

bool MotionAuthoringController::Anim2dReparentNode(std::uint32_t nodeLocalIdx, std::uint32_t newParentLocalIdx) {
    if (!loaded_ || !anim2dAsset_ || nodeLocalIdx == 0u || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& mounts = next.clips[activeClipIdx_].mounts;
    const std::uint32_t mIdx = nodeLocalIdx - 1u;
    if (mIdx >= mounts.size()) return false;
    if (newParentLocalIdx == 0u || newParentLocalIdx == MOTION_EDITOR_INVALID_INDEX) {
        mounts[mIdx].attachMountName.clear();
    } else if (newParentLocalIdx - 1u < mounts.size() && newParentLocalIdx != nodeLocalIdx) {
        mounts[mIdx].attachMountName = mounts[newParentLocalIdx - 1u].name;
    } else {
        return false;
    }
    return Anim2dCommitAsset("Reparent Mount", std::move(next));
}

bool MotionAuthoringController::Anim2dPatchNodeRestTransform(
    std::uint32_t nodeLocalIdx,
    float x,
    float y,
    float rotationRad,
    float /*scaleX*/,
    float /*scaleY*/,
    bool hidden,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || nodeLocalIdx == 0u || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    const std::uint32_t mIdx = nodeLocalIdx - 1u;
    if (mIdx >= anim2dAsset_->clips[activeClipIdx_].mounts.size()) return false;
    auto next = *anim2dAsset_;
    auto& m = next.clips[activeClipIdx_].mounts[mIdx];
    const float ppu = std::max(1.0f, next.pixelsPerUnit);
    const bool mirrorX = Anim2dIsCurrentDirMirrored(activeClipIdx_);
    const float rawLocalX = (x - 256.0f) / ppu;
    const float rawLocalY = (256.0f - y) / ppu;
    const float rawRotDeg = -rotationRad * kRadToDeg;
    m.x = (mirrorX && m.inheritFlipX) ? -rawLocalX : rawLocalX;
    m.y = rawLocalY;
    m.rotationDeg = (mirrorX && m.inheritFlipX) ? -rawRotDeg : rawRotDeg;
    m.visible = !hidden;
    return Anim2dCommitAsset("Transform Mount", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::Anim2dAddTrack(
    std::uint32_t clipIdx,
    std::uint32_t /*targetNodeLocalIdx*/,
    std::uint32_t* outTrackGlobalIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    Anim2DVisualTrackDef vt{};
    vt.name = "Layer_" + std::to_string(anim2dAsset_->clips[clipIdx].visualTracks.size() + 1u);
    vt.slotName = anim2dAsset_->clips[clipIdx].defaultSlot.empty()
        ? anim2dAsset_->defaultSlot
        : anim2dAsset_->clips[clipIdx].defaultSlot;
    std::uint32_t vtIdx = 0u;
    if (!AddVisualTrackAnim2D(clipIdx, vt, &vtIdx)) return false;
    if (outTrackGlobalIdx) *outTrackGlobalIdx = vtIdx;
    return true;
}

bool MotionAuthoringController::Anim2dAddKeyframe(
    std::uint32_t trackGlobalIdx,
    const motion_editor_keyframe_t& kf,
    std::uint32_t* outGlobalIdx) {
    if (!loaded_ || !anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    const auto& clip = anim2dAsset_->clips[activeClipIdx_];
    std::string_view kind = "visual";
    std::uint32_t idx = trackGlobalIdx;
    if (trackGlobalIdx >= clip.visualTracks.size() && trackGlobalIdx < clip.visualTracks.size() + clip.mounts.size()) {
        kind = "mount";
        idx = static_cast<std::uint32_t>(trackGlobalIdx - clip.visualTracks.size());
    } else if (trackGlobalIdx >= clip.visualTracks.size() + clip.mounts.size()) {
        kind = "audio";
        idx = static_cast<std::uint32_t>(trackGlobalIdx - clip.visualTracks.size() - clip.mounts.size());
    }
    Anim2DTrackKeyframe tk{};
    tk.timeSec = kf.time_sec;
    tk.x = kf.scalar_value;
    tk.interp = static_cast<Anim2DKeyframeInterp>(std::min<std::uint8_t>(kf.interp_kind, 4u));
    std::int32_t outKi = -1;
    if (!UpsertTrackKeyframeAnim2D(activeClipIdx_, kind, idx, kf.time_sec, tk, &outKi)) return false;
    if (outGlobalIdx && outKi >= 0) *outGlobalIdx = static_cast<std::uint32_t>(outKi);
    return true;
}

bool MotionAuthoringController::Anim2dRemoveKeyframe(
    std::uint32_t trackGlobalIdx,
    std::uint32_t keyframeLocalIdx) {
    if (!loaded_ || !anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    const auto& clip = anim2dAsset_->clips[activeClipIdx_];
    if (trackGlobalIdx < clip.visualTracks.size()) {
        return RemoveTrackKeyframeAnim2D(activeClipIdx_, "visual", trackGlobalIdx, keyframeLocalIdx);
    }
    if (trackGlobalIdx < clip.visualTracks.size() + clip.mounts.size()) {
        return RemoveTrackKeyframeAnim2D(
            activeClipIdx_, "mount",
            static_cast<std::uint32_t>(trackGlobalIdx - clip.visualTracks.size()),
            keyframeLocalIdx);
    }
    return RemoveTrackKeyframeAnim2D(
        activeClipIdx_, "audio",
        static_cast<std::uint32_t>(trackGlobalIdx - clip.visualTracks.size() - clip.mounts.size()),
        keyframeLocalIdx);
}

bool MotionAuthoringController::Anim2dAutoKeyNodeTransform(std::uint32_t nodeLocalIdx, float timeSec) {
    if (!loaded_ || !anim2dAsset_ || nodeLocalIdx == 0u || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    const std::uint32_t mIdx = nodeLocalIdx - 1u;
    const auto& mounts = anim2dAsset_->clips[activeClipIdx_].mounts;
    if (mIdx >= mounts.size()) return false;
    Anim2DTrackKeyframe kf{};
    kf.timeSec = std::max(0.0f, timeSec);
    kf.x = mounts[mIdx].x;
    kf.y = mounts[mIdx].y;
    kf.rotationDeg = mounts[mIdx].rotationDeg;
    return UpsertTrackKeyframeAnim2D(activeClipIdx_, "mount", mIdx, kf.timeSec, kf);
}

// ============================================================================
// Actor2D Root Properties, Slots, Skins & Default Equipment
// ============================================================================

bool MotionAuthoringController::PatchActorPropsAnim2D(
    std::string_view name,
    std::string_view defaultState,
    std::string_view defaultSlot,
    std::string_view defaultSkin,
    std::string_view controllerScript,
    float pixelsPerUnit,
    float defaultFps,
    bool ySortDefault,
    bool hasBodyBox,
    float bodyHalfW,
    float bodyHalfH,
    float bodyOffsetX,
    float bodyOffsetY,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!name.empty()) next.name = std::string(name);
    if (!defaultState.empty()) next.defaultState = std::string(defaultState);
    if (!defaultSlot.empty()) next.defaultSlot = std::string(defaultSlot);
    next.defaultSkin = std::string(defaultSkin);
    next.controllerScript = std::string(controllerScript);
    next.pixelsPerUnit = std::max(1.0f, pixelsPerUnit);
    next.defaultFps = std::max(1.0f, defaultFps);
    next.ySortDefault = ySortDefault;
    next.hasBodyBox = hasBodyBox;
    next.bodyHalfW = std::max(0.02f, bodyHalfW);
    next.bodyHalfH = std::max(0.02f, bodyHalfH);
    next.bodyOffsetX = bodyOffsetX;
    next.bodyOffsetY = bodyOffsetY;
    anim2dPreviewSkin_ = next.defaultSkin;
    return Anim2dCommitAsset("Update Actor2D Properties", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::SetControllerScriptAnim2D(std::string_view scriptPath) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    next.controllerScript = std::string(scriptPath);
    return Anim2dCommitAsset("Set Actor2D Controller Script", std::move(next));
}

bool MotionAuthoringController::AddOrPatchSlotAnim2D(
    std::string_view name,
    std::string_view baseColorPath,
    std::string_view normalMapPath,
    std::string_view emissiveMapPath,
    std::string_view maskMapPath,
    bool packedSpriteMaps,
    bool lit2D,
    bool useMaskTint,
    std::uint8_t blendMode,
    bool baseIsSlicedAtlas) {
    if (!loaded_ || !anim2dAsset_ || name.empty()) return false;
    auto next = *anim2dAsset_;
    Anim2DSlotDef* dst = nullptr;
    for (auto& sl : next.slots) {
        if (sl.name == name) {
            dst = &sl;
            break;
        }
    }
    if (!dst) {
        next.slots.emplace_back();
        dst = &next.slots.back();
        dst->name = std::string(name);
    }
    // A freshly created clip has a timing-only Body frame. Binding a sliced atlas
    // would turn that placeholder into a full-atlas frame. Leave legacy or expressly
    // textured/edited frames alone, and make the cleanup part of the slot transaction.
    if (baseIsSlicedAtlas && !baseColorPath.empty() && dst->baseColorPath.empty()) {
        for (auto& clip : next.clips) {
            const auto& defaultSlot = clip.defaultSlot.empty() ? next.defaultSlot : clip.defaultSlot;
            for (auto& track : clip.visualTracks) {
                const auto& frameSlot = track.slotName.empty() ? defaultSlot : track.slotName;
                if (frameSlot != name || track.name != "Body" || track.frames.size() != 1u ||
                    !track.attachMountName.empty() || !track.slicePattern.empty() ||
                    !track.dirOverrides.empty() || !track.keyframes.empty() || !track.curves.empty()) continue;
                const auto& frame = track.frames.front();
                if (frame.sliceName.empty() && frame.texturePath.empty() && frame.startTimeSec == 0.0f &&
                    frame.x == 0.0f && frame.y == 0.0f && frame.rotationDeg == 0.0f &&
                    frame.pivotX == 0.5f && frame.pivotY == 0.5f &&
                    frame.worldWidth == 0.0f && frame.worldHeight == 0.0f && !frame.flipX && !frame.flipY) {
                    track.frames.clear();
                }
            }
        }
    }
    dst->baseColorPath = std::string(baseColorPath);
    dst->normalMapPath = std::string(normalMapPath);
    dst->emissiveMapPath = std::string(emissiveMapPath);
    dst->maskMapPath = std::string(maskMapPath);
    dst->packedSpriteMaps = packedSpriteMaps;
    dst->lit2D = lit2D;
    dst->useMaskTint = useMaskTint;
    dst->blendMode = static_cast<Anim2DBlendMode>(std::min<std::uint8_t>(blendMode, 2u));
    if (next.defaultSlot.empty()) next.defaultSlot = dst->name;
    return Anim2dCommitAsset("Update Slot '" + dst->name + "'", std::move(next));
}

bool MotionAuthoringController::RemoveSlotAnim2D(std::uint32_t slotIdx) {
    if (!loaded_ || !anim2dAsset_ || slotIdx >= anim2dAsset_->slots.size()) return false;
    auto next = *anim2dAsset_;
    next.slots.erase(next.slots.begin() + static_cast<std::ptrdiff_t>(slotIdx));
    if (!next.slots.empty() && next.FindSlotIndex(next.defaultSlot) == kInvalidIndex) {
        next.defaultSlot = next.slots[0].name;
    }
    return Anim2dCommitAsset("Remove Slot", std::move(next));
}

bool MotionAuthoringController::AddOrPatchSkinAnim2D(
    std::string_view skinName,
    std::string_view slotName,
    std::string_view baseColorPath,
    std::string_view normalMapPath,
    std::string_view emissiveMapPath) {
    if (!loaded_ || !anim2dAsset_ || skinName.empty()) return false;
    auto next = *anim2dAsset_;
    Anim2DSkinDef* skin = nullptr;
    for (auto& sk : next.skins) {
        if (sk.name == skinName) {
            skin = &sk;
            break;
        }
    }
    if (!skin) {
        next.skins.emplace_back();
        skin = &next.skins.back();
        skin->name = std::string(skinName);
    }
    if (!slotName.empty()) {
        Anim2DSkinOverride* ov = nullptr;
        for (auto& o : skin->overrides) {
            if (o.slotName == slotName) { ov = &o; break; }
        }
        if (!ov) {
            skin->overrides.emplace_back();
            ov = &skin->overrides.back();
            ov->slotName = std::string(slotName);
        }
        ov->baseColorPath = std::string(baseColorPath);
        ov->normalMapPath = std::string(normalMapPath);
        ov->emissiveMapPath = std::string(emissiveMapPath);
    }
    return Anim2dCommitAsset("Update Skin '" + skin->name + "'", std::move(next));
}

bool MotionAuthoringController::RemoveSkinAnim2D(std::uint32_t skinIdx) {
    if (!loaded_ || !anim2dAsset_ || skinIdx >= anim2dAsset_->skins.size()) return false;
    auto next = *anim2dAsset_;
    const std::string removedName = next.skins[skinIdx].name;
    next.skins.erase(next.skins.begin() + static_cast<std::ptrdiff_t>(skinIdx));
    if (next.defaultSkin == removedName) next.defaultSkin.clear();
    if (anim2dPreviewSkin_ == removedName) anim2dPreviewSkin_.clear();
    return Anim2dCommitAsset("Remove Skin", std::move(next));
}

bool MotionAuthoringController::AddOrPatchEquipAnim2D(
    std::uint32_t equipIdxOrInvalid,
    const Anim2DEquipDef& eq,
    std::uint32_t* outIdx) {
    if (!loaded_ || !anim2dAsset_ || eq.mountName.empty()) return false;
    auto next = *anim2dAsset_;
    std::uint32_t idx = equipIdxOrInvalid;
    if (idx < next.equips.size()) {
        next.equips[idx] = eq;
    } else {
        idx = static_cast<std::uint32_t>(next.equips.size());
        next.equips.push_back(eq);
    }
    if (outIdx) *outIdx = idx;
    return Anim2dCommitAsset("Update Default Equip '" + eq.mountName + "'", std::move(next));
}

bool MotionAuthoringController::RemoveEquipAnim2D(std::uint32_t equipIdx) {
    if (!loaded_ || !anim2dAsset_ || equipIdx >= anim2dAsset_->equips.size()) return false;
    auto next = *anim2dAsset_;
    next.equips.erase(next.equips.begin() + static_cast<std::ptrdiff_t>(equipIdx));
    return Anim2dCommitAsset("Remove Default Equip", std::move(next));
}

// ============================================================================
// Animation (Clip) CRUD
// ============================================================================

bool MotionAuthoringController::Anim2dAddClip(
    std::string_view name,
    float durationSec,
    std::uint8_t loopMode,
    std::uint32_t* outClipIdx,
    bool startEmptyVisualTrack) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    std::string clipName = MakeUniqueClipName(
        next,
        name.empty() ? ("Anim_" + std::to_string(next.clips.size() + 1u)) : std::string(name));
    Anim2DClipDef clip{};
    clip.name = clipName;
    clip.defaultSlot = next.defaultSlot.empty() ? "body" : next.defaultSlot;
    clip.dirMode = Anim2DDirectionMode::Single;
    clip.loopMode = static_cast<Anim2DLoopMode>(std::min<std::uint8_t>(loopMode, 2u));
    clip.fps = std::max(1.0f, next.defaultFps);

    Anim2DVisualTrackDef body{};
    body.name = "Body";
    body.slotName = clip.defaultSlot;
    if (!startEmptyVisualTrack) {
        Anim2DVisualFrameDef f0{};
        f0.startTimeSec = 0.0f;
        f0.durationSec = (durationSec > 0.01f) ? durationSec : (1.0f / clip.fps);
        body.frames.push_back(std::move(f0));
    }
    clip.visualTracks.push_back(std::move(body));

    const std::uint32_t newIdx = static_cast<std::uint32_t>(next.clips.size());
    next.clips.push_back(std::move(clip));
    if (!Anim2dCommitAsset("Add Animation '" + clipName + "'", std::move(next))) return false;
    activeClipIdx_ = newIdx;
    if (outClipIdx) *outClipIdx = newIdx;
    return true;
}

bool MotionAuthoringController::Anim2dRemoveClip(std::uint32_t clipIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    const std::string removedClip = next.clips[clipIdx].name;
    next.clips.erase(next.clips.begin() + static_cast<std::ptrdiff_t>(clipIdx));
    const std::string fallbackClip = next.clips.empty() ? std::string{} : next.clips.front().name;
    for (auto& lay : next.layers) {
        for (auto& st : lay.states) {
            if (st.clipName == removedClip) st.clipName = fallbackClip;
            st.blendPoints.erase(
                std::remove_if(st.blendPoints.begin(), st.blendPoints.end(),
                    [&removedClip](const Anim2DBlendPoint2D& bp) { return bp.clipName == removedClip; }),
                st.blendPoints.end());
        }
    }
    if (activeClipIdx_ >= next.clips.size() && !next.clips.empty()) {
        activeClipIdx_ = static_cast<std::uint32_t>(next.clips.size() - 1u);
    }
    return Anim2dCommitAsset("Remove Animation", std::move(next));
}

bool MotionAuthoringController::Anim2dPatchClip(
    std::uint32_t clipIdx,
    std::string_view name,
    float /*durationSec*/,
    float fps,
    std::uint8_t loopMode,
    std::string_view groupName,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& c = next.clips[clipIdx];
    const std::string oldName = c.name;
    if (!name.empty()) c.name = std::string(name);
    c.groupName = std::string(groupName);
    c.fps = std::max(1.0f, fps);
    c.loopMode = static_cast<Anim2DLoopMode>(std::min<std::uint8_t>(loopMode, 2u));
    if (oldName != c.name) {
        for (auto& lay : next.layers) {
            for (auto& st : lay.states) {
                if (st.clipName == oldName) st.clipName = c.name;
                for (auto& bp : st.blendPoints) {
                    if (bp.clipName == oldName) bp.clipName = c.name;
                }
            }
        }
    }
    return Anim2dCommitAsset("Update Animation '" + c.name + "'", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::PatchClipAnim2D(
    std::uint32_t clipIdx,
    std::string_view name,
    std::string_view groupName,
    std::string_view defaultSlot,
    std::uint8_t dirMode,
    std::uint8_t loopMode,
    float fps) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& c = next.clips[clipIdx];
    const std::string oldName = c.name;
    if (!name.empty()) c.name = std::string(name);
    c.groupName = std::string(groupName);
    if (!defaultSlot.empty()) c.defaultSlot = std::string(defaultSlot);
    c.dirMode = static_cast<Anim2DDirectionMode>(std::min<std::uint8_t>(dirMode, 5u));
    c.loopMode = static_cast<Anim2DLoopMode>(std::min<std::uint8_t>(loopMode, 2u));
    c.fps = std::max(1.0f, fps);
    if (oldName != c.name) {
        for (auto& lay : next.layers) {
            for (auto& st : lay.states) {
                if (st.clipName == oldName) st.clipName = c.name;
                for (auto& bp : st.blendPoints) {
                    if (bp.clipName == oldName) bp.clipName = c.name;
                }
            }
        }
    }
    return Anim2dCommitAsset("Update Animation '" + c.name + "'", std::move(next));
}

bool MotionAuthoringController::DuplicateClipAnim2D(std::uint32_t clipIdx, std::uint32_t* outClipIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    Anim2DClipDef dup = next.clips[clipIdx];
    dup.name = MakeUniqueClipName(next, dup.name + "_Copy");
    const std::uint32_t newIdx = static_cast<std::uint32_t>(next.clips.size());
    next.clips.push_back(std::move(dup));
    if (!Anim2dCommitAsset("Duplicate Animation", std::move(next))) return false;
    activeClipIdx_ = newIdx;
    if (outClipIdx) *outClipIdx = newIdx;
    return true;
}

// ============================================================================
// Group 1: Visual Tracks (Equal Single-Cycle Frame Strips + DirOverrides)
// ============================================================================

bool MotionAuthoringController::AddVisualTrackAnim2D(
    std::uint32_t clipIdx,
    const Anim2DVisualTrackDef& vt,
    std::uint32_t* outIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& clip = next.clips[clipIdx];
    Anim2DVisualTrackDef copy = vt;
    if (copy.name.empty()) copy.name = "Visual_" + std::to_string(clip.visualTracks.size() + 1u);
    if (copy.slotName.empty()) copy.slotName = clip.defaultSlot.empty() ? next.defaultSlot : clip.defaultSlot;
    RecomputeVisualTrackFrameStarts(copy, clip.fps);
    const std::uint32_t idx = static_cast<std::uint32_t>(clip.visualTracks.size());
    clip.visualTracks.push_back(std::move(copy));
    if (!Anim2dCommitAsset("Add Visual Track", std::move(next))) return false;
    if (outIdx) *outIdx = idx;
    return true;
}

bool MotionAuthoringController::PatchVisualTrackAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    const Anim2DVisualTrackDef& vt,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (vtIdx >= anim2dAsset_->clips[clipIdx].visualTracks.size()) return false;
    auto next = *anim2dAsset_;
    next.clips[clipIdx].visualTracks[vtIdx] = vt;
    RecomputeVisualTrackFrameStarts(next.clips[clipIdx].visualTracks[vtIdx], next.clips[clipIdx].fps);
    return Anim2dCommitAsset("Update Visual Track", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::DuplicateVisualTrackAnim2D(
    std::uint32_t srcClipIdx,
    std::uint32_t vtIdx,
    std::uint32_t dstClipIdx,
    std::uint32_t* outIdx) {
    if (!loaded_ || !anim2dAsset_) return false;
    if (srcClipIdx >= anim2dAsset_->clips.size() || dstClipIdx >= anim2dAsset_->clips.size()) return false;
    if (vtIdx >= anim2dAsset_->clips[srcClipIdx].visualTracks.size()) return false;
    auto next = *anim2dAsset_;
    Anim2DVisualTrackDef dup = next.clips[srcClipIdx].visualTracks[vtIdx];
    if (srcClipIdx == dstClipIdx) dup.name += "_Copy";
    const std::uint32_t idx = static_cast<std::uint32_t>(next.clips[dstClipIdx].visualTracks.size());
    next.clips[dstClipIdx].visualTracks.push_back(std::move(dup));
    if (!Anim2dCommitAsset("Duplicate Visual Track", std::move(next))) return false;
    if (outIdx) *outIdx = idx;
    return true;
}

bool MotionAuthoringController::RemoveVisualTrackAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto& vts = anim2dAsset_->clips[clipIdx].visualTracks;
    if (vtIdx >= vts.size()) return false;
    auto next = *anim2dAsset_;
    auto& dst = next.clips[clipIdx].visualTracks;
    dst.erase(dst.begin() + static_cast<std::ptrdiff_t>(vtIdx));
    return Anim2dCommitAsset("Remove Visual Track", std::move(next));
}

bool MotionAuthoringController::MoveVisualTrackAnim2D(std::uint32_t clipIdx, std::uint32_t vtIdx, int delta) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size() || delta == 0) return false;
    const auto sz = static_cast<int>(anim2dAsset_->clips[clipIdx].visualTracks.size());
    const int target = static_cast<int>(vtIdx) + delta;
    if (static_cast<int>(vtIdx) >= sz || target < 0 || target >= sz) return false;
    auto next = *anim2dAsset_;
    std::swap(next.clips[clipIdx].visualTracks[vtIdx], next.clips[clipIdx].visualTracks[static_cast<std::size_t>(target)]);
    return Anim2dCommitAsset("Reorder Visual Track", std::move(next));
}

bool MotionAuthoringController::InsertVisualFrameAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    std::uint32_t afterFrameIdx,
    std::uint32_t* outFrameIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& clip = next.clips[clipIdx];
    if (vtIdx >= clip.visualTracks.size()) {
        if (vtIdx == 0u) {
            Anim2DVisualTrackDef body{};
            body.name = "Body";
            body.slotName = clip.defaultSlot.empty() ? next.defaultSlot : clip.defaultSlot;
            clip.visualTracks.push_back(std::move(body));
        } else {
            return false;
        }
    }
    auto& vt = clip.visualTracks[vtIdx];
    Anim2DVisualFrameDef nf{};
    nf.durationSec = 1.0f / std::max(1.0f, clip.fps);
    if (!vt.frames.empty()) {
        const std::uint32_t srcIdx = std::min<std::uint32_t>(afterFrameIdx, static_cast<std::uint32_t>(vt.frames.size() - 1u));
        nf = vt.frames[srcIdx];
    }
    const std::uint32_t insPos = vt.frames.empty()
        ? 0u
        : std::min<std::uint32_t>(afterFrameIdx + 1u, static_cast<std::uint32_t>(vt.frames.size()));
    vt.frames.insert(vt.frames.begin() + static_cast<std::ptrdiff_t>(insPos), std::move(nf));
    RecomputeVisualTrackFrameStarts(vt, clip.fps);
    if (!Anim2dCommitAsset("Insert Visual Frame", std::move(next))) return false;
    if (outFrameIdx) *outFrameIdx = insPos;
    return true;
}

bool MotionAuthoringController::RemoveVisualFrameAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    std::uint32_t frameIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (vtIdx >= anim2dAsset_->clips[clipIdx].visualTracks.size()) return false;
    if (frameIdx >= anim2dAsset_->clips[clipIdx].visualTracks[vtIdx].frames.size()) return false;
    auto next = *anim2dAsset_;
    auto& vt = next.clips[clipIdx].visualTracks[vtIdx];
    vt.frames.erase(vt.frames.begin() + static_cast<std::ptrdiff_t>(frameIdx));
    RecomputeVisualTrackFrameStarts(vt, next.clips[clipIdx].fps);
    return Anim2dCommitAsset("Remove Visual Frame", std::move(next));
}

bool MotionAuthoringController::MoveVisualFrameAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    std::uint32_t fromIdx,
    std::uint32_t toIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (vtIdx >= anim2dAsset_->clips[clipIdx].visualTracks.size()) return false;
    const auto n = anim2dAsset_->clips[clipIdx].visualTracks[vtIdx].frames.size();
    if (fromIdx >= n || toIdx >= n || fromIdx == toIdx) return false;
    auto next = *anim2dAsset_;
    auto& vt = next.clips[clipIdx].visualTracks[vtIdx];
    auto item = std::move(vt.frames[fromIdx]);
    vt.frames.erase(vt.frames.begin() + static_cast<std::ptrdiff_t>(fromIdx));
    vt.frames.insert(vt.frames.begin() + static_cast<std::ptrdiff_t>(toIdx), std::move(item));
    RecomputeVisualTrackFrameStarts(vt, next.clips[clipIdx].fps);
    return Anim2dCommitAsset("Move Visual Frame", std::move(next));
}

bool MotionAuthoringController::SetVisualFrameDurationAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    std::uint32_t frameIdx,
    float durationSec,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (vtIdx >= anim2dAsset_->clips[clipIdx].visualTracks.size()) return false;
    if (frameIdx >= anim2dAsset_->clips[clipIdx].visualTracks[vtIdx].frames.size()) return false;
    auto next = *anim2dAsset_;
    auto& vt = next.clips[clipIdx].visualTracks[vtIdx];
    vt.frames[frameIdx].durationSec = std::max(0.01f, durationSec);
    RecomputeVisualTrackFrameStarts(vt, next.clips[clipIdx].fps);
    return Anim2dCommitAsset("Resize Frame Duration", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::PatchVisualFrameAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    std::uint32_t frameIdx,
    const Anim2DVisualFrameDef& vf,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (vtIdx >= anim2dAsset_->clips[clipIdx].visualTracks.size()) return false;
    if (frameIdx >= anim2dAsset_->clips[clipIdx].visualTracks[vtIdx].frames.size()) return false;
    auto next = *anim2dAsset_;
    auto& vt = next.clips[clipIdx].visualTracks[vtIdx];
    vt.frames[frameIdx] = vf;
    RecomputeVisualTrackFrameStarts(vt, next.clips[clipIdx].fps);
    return Anim2dCommitAsset("Update Visual Frame", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::AppendSliceToVisualTrackAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    std::string_view sliceName,
    float durationSec) {
    std::vector<std::string> one{std::string(sliceName)};
    return ApplyAtlasSlicesAnim2D(clipIdx, vtIdx, one, MOTION_EDITOR_INVALID_INDEX, {}, durationSec, false, nullptr);
}

bool MotionAuthoringController::ApplyAtlasSlicesAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    const std::vector<std::string>& sliceNames,
    std::uint32_t replaceFromFrame,
    std::string_view slotName,
    float durationSec,
    bool autoPattern,
    std::uint32_t* outLastFrameIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size() || sliceNames.empty()) return false;
    for (const auto& sl : sliceNames) {
        if (sl.empty()) return false;
    }
    auto next = *anim2dAsset_;
    auto& clip = next.clips[clipIdx];
    if (vtIdx >= clip.visualTracks.size()) {
        Anim2DVisualTrackDef vt{};
        vt.name = (clip.visualTracks.empty()) ? "Body" : ("Visual_" + std::to_string(clip.visualTracks.size() + 1u));
        vt.slotName = !slotName.empty() ? std::string(slotName)
                                        : (clip.defaultSlot.empty() ? next.defaultSlot : clip.defaultSlot);
        clip.visualTracks.push_back(std::move(vt));
        vtIdx = static_cast<std::uint32_t>(clip.visualTracks.size() - 1u);
    }
    auto& vt = clip.visualTracks[vtIdx];
    if (!slotName.empty()) vt.slotName = std::string(slotName);
    const float defaultDur = (durationSec > 0.01f)
        ? durationSec
        : (!vt.frames.empty() ? std::max(0.01f, vt.frames.back().durationSec) : (1.0f / std::max(1.0f, clip.fps)));

    std::uint32_t lastIdx = 0u;
    if (replaceFromFrame != MOTION_EDITOR_INVALID_INDEX) {
        std::uint32_t cursor = replaceFromFrame;
        for (const auto& sl : sliceNames) {
            if (cursor >= vt.frames.size()) {
                Anim2DVisualFrameDef nf{};
                nf.durationSec = (!vt.frames.empty() && durationSec <= 0.01f)
                    ? std::max(0.01f, vt.frames.back().durationSec)
                    : defaultDur;
                vt.frames.push_back(std::move(nf));
            }
            vt.frames[cursor].sliceName = sl;
            if (durationSec > 0.01f) vt.frames[cursor].durationSec = defaultDur;
            lastIdx = cursor;
            ++cursor;
        }
    } else {
        for (const auto& sl : sliceNames) {
            Anim2DVisualFrameDef nf{};
            nf.sliceName = sl;
            nf.durationSec = defaultDur;
            lastIdx = static_cast<std::uint32_t>(vt.frames.size());
            vt.frames.push_back(std::move(nf));
        }
    }

    if (autoPattern) {
        const std::string pat = DetectSlicePatternFromNames(sliceNames);
        if (!pat.empty()) {
            vt.slicePattern = pat;
        }
    }

    RecomputeVisualTrackFrameStarts(vt, clip.fps);
    if (!Anim2dCommitAsset("Apply Atlas Slices", std::move(next))) return false;
    if (outLastFrameIdx) *outLastFrameIdx = lastIdx;
    return true;
}

bool MotionAuthoringController::UpsertVisualDirOverrideAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    const Anim2DVisualDirOverride& ov,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (vtIdx >= anim2dAsset_->clips[clipIdx].visualTracks.size()) return false;
    auto next = *anim2dAsset_;
    auto& ovs = next.clips[clipIdx].visualTracks[vtIdx].dirOverrides;
    bool updated = false;
    for (auto& existing : ovs) {
        if (existing.dirIndex == ov.dirIndex && existing.frameIndex == ov.frameIndex) {
            existing = ov;
            updated = true;
            break;
        }
    }
    if (!updated) ovs.push_back(ov);
    return Anim2dCommitAsset("Set Direction Override", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::RemoveVisualDirOverrideAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    std::int32_t dirIndex,
    std::int32_t frameIndex) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (vtIdx >= anim2dAsset_->clips[clipIdx].visualTracks.size()) return false;
    auto next = *anim2dAsset_;
    auto& ovs = next.clips[clipIdx].visualTracks[vtIdx].dirOverrides;
    const auto oldSize = ovs.size();
    ovs.erase(
        std::remove_if(ovs.begin(), ovs.end(), [dirIndex, frameIndex](const Anim2DVisualDirOverride& o) {
            return o.dirIndex == dirIndex && o.frameIndex == frameIndex;
        }),
        ovs.end());
    if (ovs.size() == oldSize) return false;
    return Anim2dCommitAsset("Reset Direction Override", std::move(next));
}

bool MotionAuthoringController::AutoGroupSlicesToClipsAnim2D(
    std::string_view slotName,
    std::string_view baseColorPath,
    std::string_view normalMapPath,
    std::string_view emissiveMapPath,
    const std::vector<std::string>& sliceNames,
    std::int32_t dirModeOverride,
    float fps,
    std::uint32_t* outFirstClipIdx) {
    if (!loaded_ || !anim2dAsset_ || sliceNames.empty()) return false;
    auto next = *anim2dAsset_;
    const std::string resolvedSlot = slotName.empty() ? (next.defaultSlot.empty() ? "body" : next.defaultSlot) : std::string(slotName);
    Anim2DSlotDef* slot = nullptr;
    for (auto& sl : next.slots) {
        if (sl.name == resolvedSlot) { slot = &sl; break; }
    }
    if (!slot) {
        next.slots.emplace_back();
        slot = &next.slots.back();
        slot->name = resolvedSlot;
    }
    if (!baseColorPath.empty()) slot->baseColorPath = std::string(baseColorPath);
    if (!normalMapPath.empty()) slot->normalMapPath = std::string(normalMapPath);
    if (!emissiveMapPath.empty()) slot->emissiveMapPath = std::string(emissiveMapPath);

    // Group slices by prefix before trailing digits (e.g., "idle_00", "run_00")
    std::map<std::string, std::vector<std::string>> groups;
    for (const auto& s : sliceNames) {
        std::size_t end = s.size();
        while (end > 0u && std::isdigit(static_cast<unsigned char>(s[end - 1u]))) --end;
        while (end > 0u && (s[end - 1u] == '_' || s[end - 1u] == '-')) --end;
        std::string gName = (end > 0u) ? s.substr(0u, end) : std::string("Clip");
        groups[gName].push_back(s);
    }

    const float effFps = std::max(1.0f, fps);
    const std::uint32_t firstIdx = static_cast<std::uint32_t>(next.clips.size());
    for (auto& [gName, slices] : groups) {
        Anim2DClipDef clip{};
        clip.name = gName;
        clip.defaultSlot = resolvedSlot;
        clip.fps = effFps;
        clip.loopMode = Anim2DLoopMode::Loop;
        clip.dirMode = (dirModeOverride >= 0 && dirModeOverride <= 5)
            ? static_cast<Anim2DDirectionMode>(dirModeOverride)
            : Anim2DDirectionMode::Single;

        Anim2DVisualTrackDef vt{};
        vt.name = "Body";
        vt.slotName = resolvedSlot;
        vt.slicePattern = DetectSlicePatternFromNames(slices);
        for (const auto& sl : slices) {
            Anim2DVisualFrameDef vf{};
            vf.sliceName = sl;
            vf.durationSec = 1.0f / effFps;
            vt.frames.push_back(std::move(vf));
        }
        RecomputeVisualTrackFrameStarts(vt, effFps);
        clip.visualTracks.push_back(std::move(vt));
        next.clips.push_back(std::move(clip));
    }
    if (!Anim2dCommitAsset("Auto-Group Atlas Slices", std::move(next))) return false;
    activeClipIdx_ = firstIdx;
    if (outFirstClipIdx) *outFirstClipIdx = firstIdx;
    return true;
}

// ============================================================================
// Group 2: Mount Tracks (Hitbox / Hurtbox / Trigger / AnchorPoint + dirKeys)
// ============================================================================

bool MotionAuthoringController::AddMountAnim2D(
    std::uint32_t clipIdx,
    const Anim2DMountDef& m,
    std::uint32_t* outIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& mounts = next.clips[clipIdx].mounts;
    Anim2DMountDef copy = m;
    if (copy.name.empty()) copy.name = std::string(MountKindToString(copy.kind)) + "_" + std::to_string(mounts.size() + 1u);
    const std::uint32_t idx = static_cast<std::uint32_t>(mounts.size());
    mounts.push_back(std::move(copy));
    if (!Anim2dCommitAsset("Add Mount Track", std::move(next))) return false;
    if (outIdx) *outIdx = idx;
    return true;
}

bool MotionAuthoringController::PatchMountAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t mIdx,
    const Anim2DMountDef& m,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (mIdx >= anim2dAsset_->clips[clipIdx].mounts.size()) return false;
    auto next = *anim2dAsset_;
    next.clips[clipIdx].mounts[mIdx] = m;
    return Anim2dCommitAsset("Update Mount Track", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::DuplicateMountAnim2D(
    std::uint32_t srcClipIdx,
    std::uint32_t mIdx,
    std::uint32_t dstClipIdx,
    std::uint32_t* outIdx) {
    if (!loaded_ || !anim2dAsset_) return false;
    if (srcClipIdx >= anim2dAsset_->clips.size() || dstClipIdx >= anim2dAsset_->clips.size()) return false;
    if (mIdx >= anim2dAsset_->clips[srcClipIdx].mounts.size()) return false;
    auto next = *anim2dAsset_;
    Anim2DMountDef dup = next.clips[srcClipIdx].mounts[mIdx];
    if (srcClipIdx == dstClipIdx) dup.name += "_Copy";
    const std::uint32_t idx = static_cast<std::uint32_t>(next.clips[dstClipIdx].mounts.size());
    next.clips[dstClipIdx].mounts.push_back(std::move(dup));
    if (!Anim2dCommitAsset("Duplicate Mount Track", std::move(next))) return false;
    if (outIdx) *outIdx = idx;
    return true;
}

bool MotionAuthoringController::RemoveMountAnim2D(std::uint32_t clipIdx, std::uint32_t mIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (mIdx >= anim2dAsset_->clips[clipIdx].mounts.size()) return false;
    auto next = *anim2dAsset_;
    auto& mounts = next.clips[clipIdx].mounts;
    mounts.erase(mounts.begin() + static_cast<std::ptrdiff_t>(mIdx));
    return Anim2dCommitAsset("Remove Mount Track", std::move(next));
}

bool MotionAuthoringController::MoveMountAnim2D(std::uint32_t clipIdx, std::uint32_t mIdx, int delta) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size() || delta == 0) return false;
    const auto sz = static_cast<int>(anim2dAsset_->clips[clipIdx].mounts.size());
    const int target = static_cast<int>(mIdx) + delta;
    if (static_cast<int>(mIdx) >= sz || target < 0 || target >= sz) return false;
    auto next = *anim2dAsset_;
    std::swap(next.clips[clipIdx].mounts[mIdx], next.clips[clipIdx].mounts[static_cast<std::size_t>(target)]);
    return Anim2dCommitAsset("Reorder Mount Track", std::move(next));
}

bool MotionAuthoringController::UpsertMountDirKeyAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t mIdx,
    const Anim2DMountDirKey& dk,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (mIdx >= anim2dAsset_->clips[clipIdx].mounts.size()) return false;
    auto next = *anim2dAsset_;
    auto& m = next.clips[clipIdx].mounts[mIdx];
    m.byDir = true;
    bool updated = false;
    for (auto& existing : m.dirKeys) {
        if (existing.dirIndex == dk.dirIndex) {
            existing = dk;
            updated = true;
            break;
        }
    }
    if (!updated) {
        m.dirKeys.push_back(dk);
        std::sort(m.dirKeys.begin(), m.dirKeys.end(),
            [](const Anim2DMountDirKey& a, const Anim2DMountDirKey& b) { return a.dirIndex < b.dirIndex; });
    }
    return Anim2dCommitAsset("Set Mount Dir Key", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::RemoveMountDirKeyAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t mIdx,
    std::int32_t dirIndex) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (mIdx >= anim2dAsset_->clips[clipIdx].mounts.size()) return false;
    auto next = *anim2dAsset_;
    auto& dks = next.clips[clipIdx].mounts[mIdx].dirKeys;
    const auto oldSz = dks.size();
    dks.erase(
        std::remove_if(dks.begin(), dks.end(), [dirIndex](const Anim2DMountDirKey& k) { return k.dirIndex == dirIndex; }),
        dks.end());
    if (dks.size() == oldSz) return false;
    return Anim2dCommitAsset("Remove Mount Dir Key", std::move(next));
}

bool MotionAuthoringController::Anim2dAddCollider(const motion_editor_collider_t& col, std::uint32_t* outColliderIdx) {
    if (!loaded_ || !anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);
    Anim2DMountDef m{};
    m.name = "Collider_" + std::to_string(anim2dAsset_->clips[activeClipIdx_].mounts.size() + 1u);
    m.kind = static_cast<Anim2DMountKind>(std::min<std::uint8_t>(col.role, 2u));
    m.shape = static_cast<Anim2DColliderShape>(std::min<std::uint8_t>(col.shape, 2u));
    m.layerMask = col.layer_mask;
    m.x = col.offset_x / ppu;
    m.y = -col.offset_y / ppu;
    m.halfW = std::max(0.02f, col.half_w / ppu);
    m.halfH = std::max(0.02f, col.half_h / ppu);
    m.rotationDeg = -col.rotation_rad * kRadToDeg;
    return AddMountAnim2D(activeClipIdx_, m, outColliderIdx);
}

bool MotionAuthoringController::Anim2dRemoveCollider(std::uint32_t colliderIdx) {
    if (!loaded_ || !anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    const auto& mounts = anim2dAsset_->clips[activeClipIdx_].mounts;
    std::uint32_t cursor = 0u;
    for (std::uint32_t mi = 0u; mi < static_cast<std::uint32_t>(mounts.size()); ++mi) {
        if (mounts[mi].kind == Anim2DMountKind::AnchorPoint) continue;
        if (cursor == colliderIdx) return RemoveMountAnim2D(activeClipIdx_, mi);
        ++cursor;
    }
    return false;
}

bool MotionAuthoringController::Anim2dPatchCollider(
    std::uint32_t colliderIdx,
    const motion_editor_collider_t& col,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || activeClipIdx_ >= anim2dAsset_->clips.size()) return false;
    const auto& mounts = anim2dAsset_->clips[activeClipIdx_].mounts;
    std::uint32_t cursor = 0u;
    for (std::uint32_t mi = 0u; mi < static_cast<std::uint32_t>(mounts.size()); ++mi) {
        if (mounts[mi].kind == Anim2DMountKind::AnchorPoint) continue;
        if (cursor == colliderIdx) {
            const float ppu = std::max(1.0f, anim2dAsset_->pixelsPerUnit);
            Anim2DMountDef patched = mounts[mi];
            patched.kind = static_cast<Anim2DMountKind>(std::min<std::uint8_t>(col.role, 2u));
            patched.shape = static_cast<Anim2DColliderShape>(std::min<std::uint8_t>(col.shape, 2u));
            patched.layerMask = col.layer_mask;
            patched.x = col.offset_x / ppu;
            patched.y = -col.offset_y / ppu;
            patched.halfW = std::max(0.02f, col.half_w / ppu);
            patched.halfH = std::max(0.02f, col.half_h / ppu);
            patched.rotationDeg = -col.rotation_rad * kRadToDeg;
            return PatchMountAnim2D(activeClipIdx_, mi, patched, std::move(mergeKey));
        }
        ++cursor;
    }
    return false;
}

// ============================================================================
// Group 3: Audio Tracks
// ============================================================================

bool MotionAuthoringController::AddAudioAnim2D(
    std::uint32_t clipIdx,
    const Anim2DAudioDef& au,
    std::uint32_t* outIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& audios = next.clips[clipIdx].audios;
    Anim2DAudioDef copy = au;
    if (copy.name.empty()) copy.name = "Audio_" + std::to_string(audios.size() + 1u);
    const std::uint32_t idx = static_cast<std::uint32_t>(audios.size());
    audios.push_back(std::move(copy));
    if (!Anim2dCommitAsset("Add Audio Track", std::move(next))) return false;
    if (outIdx) *outIdx = idx;
    return true;
}

bool MotionAuthoringController::PatchAudioAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t aIdx,
    const Anim2DAudioDef& au,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (aIdx >= anim2dAsset_->clips[clipIdx].audios.size()) return false;
    auto next = *anim2dAsset_;
    next.clips[clipIdx].audios[aIdx] = au;
    return Anim2dCommitAsset("Update Audio Track", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::DuplicateAudioAnim2D(
    std::uint32_t srcClipIdx,
    std::uint32_t aIdx,
    std::uint32_t dstClipIdx,
    std::uint32_t* outIdx) {
    if (!loaded_ || !anim2dAsset_) return false;
    if (srcClipIdx >= anim2dAsset_->clips.size() || dstClipIdx >= anim2dAsset_->clips.size()) return false;
    if (aIdx >= anim2dAsset_->clips[srcClipIdx].audios.size()) return false;
    auto next = *anim2dAsset_;
    Anim2DAudioDef dup = next.clips[srcClipIdx].audios[aIdx];
    if (srcClipIdx == dstClipIdx) dup.name += "_Copy";
    const std::uint32_t idx = static_cast<std::uint32_t>(next.clips[dstClipIdx].audios.size());
    next.clips[dstClipIdx].audios.push_back(std::move(dup));
    if (!Anim2dCommitAsset("Duplicate Audio Track", std::move(next))) return false;
    if (outIdx) *outIdx = idx;
    return true;
}

bool MotionAuthoringController::RemoveAudioAnim2D(std::uint32_t clipIdx, std::uint32_t aIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (aIdx >= anim2dAsset_->clips[clipIdx].audios.size()) return false;
    auto next = *anim2dAsset_;
    auto& audios = next.clips[clipIdx].audios;
    audios.erase(audios.begin() + static_cast<std::ptrdiff_t>(aIdx));
    return Anim2dCommitAsset("Remove Audio Track", std::move(next));
}

bool MotionAuthoringController::MoveAudioAnim2D(std::uint32_t clipIdx, std::uint32_t aIdx, int delta) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size() || delta == 0) return false;
    const auto sz = static_cast<int>(anim2dAsset_->clips[clipIdx].audios.size());
    const int target = static_cast<int>(aIdx) + delta;
    if (static_cast<int>(aIdx) >= sz || target < 0 || target >= sz) return false;
    auto next = *anim2dAsset_;
    std::swap(next.clips[clipIdx].audios[aIdx], next.clips[clipIdx].audios[static_cast<std::size_t>(target)]);
    return Anim2dCommitAsset("Reorder Audio Track", std::move(next));
}

// ============================================================================
// Group 4: Events & Combat Windows
// ============================================================================

bool MotionAuthoringController::Anim2dAddEventKey(std::uint32_t clipIdx, const motion_editor_event_key_t& ev) {
    Anim2DEventKey ek{};
    ek.name = (ev.name[0] != '\0') ? std::string(ev.name) : "Event";
    ek.timeSec = std::max(0.0f, ev.time_sec);
    ek.intArg = ev.int_arg;
    ek.floatArg = ev.float_arg;
    ek.stringArg = std::string(ev.string_arg);
    return AddEventKeyFullAnim2D(clipIdx, ek, nullptr);
}

bool MotionAuthoringController::Anim2dPatchEventKey(
    std::uint32_t clipIdx,
    std::uint32_t eventLocalIdx,
    const motion_editor_event_key_t& ev) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (eventLocalIdx >= anim2dAsset_->clips[clipIdx].events.size()) return false;
    Anim2DEventKey ek = anim2dAsset_->clips[clipIdx].events[eventLocalIdx];
    if (ev.name[0] != '\0') ek.name = ev.name;
    ek.timeSec = std::max(0.0f, ev.time_sec);
    ek.intArg = ev.int_arg;
    ek.floatArg = ev.float_arg;
    ek.stringArg = ev.string_arg;
    return PatchEventKeyFullAnim2D(clipIdx, eventLocalIdx, ek);
}

bool MotionAuthoringController::Anim2dRemoveEventKey(std::uint32_t clipIdx, std::uint32_t eventLocalIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (eventLocalIdx >= anim2dAsset_->clips[clipIdx].events.size()) return false;
    auto next = *anim2dAsset_;
    auto& evs = next.clips[clipIdx].events;
    evs.erase(evs.begin() + static_cast<std::ptrdiff_t>(eventLocalIdx));
    return Anim2dCommitAsset("Remove Event Key", std::move(next));
}

bool MotionAuthoringController::AddEventKeyFullAnim2D(
    std::uint32_t clipIdx,
    const Anim2DEventKey& ev,
    std::uint32_t* outIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& evs = next.clips[clipIdx].events;
    const std::uint32_t idx = static_cast<std::uint32_t>(evs.size());
    evs.push_back(ev);
    if (!Anim2dCommitAsset("Add Event Key", std::move(next))) return false;
    if (outIdx) *outIdx = idx;
    return true;
}

bool MotionAuthoringController::PatchEventKeyFullAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t evIdx,
    const Anim2DEventKey& ev,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (evIdx >= anim2dAsset_->clips[clipIdx].events.size()) return false;
    auto next = *anim2dAsset_;
    next.clips[clipIdx].events[evIdx] = ev;
    return Anim2dCommitAsset("Update Event Key", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::MoveEventKeyAnim2D(std::uint32_t clipIdx, std::uint32_t evIdx, int delta) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size() || delta == 0) return false;
    const auto sz = static_cast<int>(anim2dAsset_->clips[clipIdx].events.size());
    const int target = static_cast<int>(evIdx) + delta;
    if (static_cast<int>(evIdx) >= sz || target < 0 || target >= sz) return false;
    auto next = *anim2dAsset_;
    std::swap(next.clips[clipIdx].events[evIdx], next.clips[clipIdx].events[static_cast<std::size_t>(target)]);
    return Anim2dCommitAsset("Reorder Event Key", std::move(next));
}

bool MotionAuthoringController::AddWindowAnim2D(
    std::uint32_t clipIdx,
    const Anim2DWindowDef& w,
    std::uint32_t* outIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& wins = next.clips[clipIdx].windows;
    Anim2DWindowDef copy = w;
    if (copy.name.empty()) copy.name = std::string(WindowKindToString(copy.kind)) + "_" + std::to_string(wins.size() + 1u);
    const std::uint32_t idx = static_cast<std::uint32_t>(wins.size());
    wins.push_back(std::move(copy));
    if (!Anim2dCommitAsset("Add Combat Window", std::move(next))) return false;
    if (outIdx) *outIdx = idx;
    return true;
}

bool MotionAuthoringController::PatchWindowAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t wIdx,
    const Anim2DWindowDef& w,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (wIdx >= anim2dAsset_->clips[clipIdx].windows.size()) return false;
    auto next = *anim2dAsset_;
    next.clips[clipIdx].windows[wIdx] = w;
    return Anim2dCommitAsset("Update Combat Window", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::RemoveWindowAnim2D(std::uint32_t clipIdx, std::uint32_t wIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    if (wIdx >= anim2dAsset_->clips[clipIdx].windows.size()) return false;
    auto next = *anim2dAsset_;
    auto& wins = next.clips[clipIdx].windows;
    wins.erase(wins.begin() + static_cast<std::ptrdiff_t>(wIdx));
    return Anim2dCommitAsset("Remove Combat Window", std::move(next));
}

bool MotionAuthoringController::MoveWindowAnim2D(std::uint32_t clipIdx, std::uint32_t wIdx, int delta) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size() || delta == 0) return false;
    const auto sz = static_cast<int>(anim2dAsset_->clips[clipIdx].windows.size());
    const int target = static_cast<int>(wIdx) + delta;
    if (static_cast<int>(wIdx) >= sz || target < 0 || target >= sz) return false;
    auto next = *anim2dAsset_;
    std::swap(next.clips[clipIdx].windows[wIdx], next.clips[clipIdx].windows[static_cast<std::size_t>(target)]);
    return Anim2dCommitAsset("Reorder Combat Window", std::move(next));
}

// ============================================================================
// Unified Per-Track Flags & Keyframes (Auto-Sorted!)
// ============================================================================

bool MotionAuthoringController::SetTrackVisibilityAnim2D(
    std::uint32_t clipIdx,
    std::string_view kind,
    std::uint32_t idx,
    bool visible) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& clip = next.clips[clipIdx];
    if ((kind == "visual" || kind == "body") && idx < clip.visualTracks.size()) {
        clip.visualTracks[idx].visible = visible;
    } else if (kind == "mount" && idx < clip.mounts.size()) {
        clip.mounts[idx].visible = visible;
    } else if (kind == "audio" && idx < clip.audios.size()) {
        clip.audios[idx].visible = visible;
    } else if (kind == "event" && idx < clip.events.size()) {
        clip.events[idx].visible = visible;
    } else if (kind == "window" && idx < clip.windows.size()) {
        clip.windows[idx].visible = visible;
    } else {
        return false;
    }
    return Anim2dCommitAsset("Toggle Track Visibility", std::move(next));
}

bool MotionAuthoringController::SetTrackLockedAnim2D(
    std::uint32_t clipIdx,
    std::string_view kind,
    std::uint32_t idx,
    bool locked) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& clip = next.clips[clipIdx];
    if ((kind == "visual" || kind == "body") && idx < clip.visualTracks.size()) {
        clip.visualTracks[idx].locked = locked;
    } else if (kind == "mount" && idx < clip.mounts.size()) {
        clip.mounts[idx].locked = locked;
    } else if (kind == "audio" && idx < clip.audios.size()) {
        clip.audios[idx].locked = locked;
    } else if (kind == "event" && idx < clip.events.size()) {
        clip.events[idx].locked = locked;
    } else if (kind == "window" && idx < clip.windows.size()) {
        clip.windows[idx].locked = locked;
    } else {
        return false;
    }
    return Anim2dCommitAsset("Toggle Track Lock", std::move(next));
}

bool MotionAuthoringController::UpsertTrackKeyframeAnim2D(
    std::uint32_t clipIdx,
    std::string_view kind,
    std::uint32_t idx,
    float timeSec,
    const Anim2DTrackKeyframe& kf,
    std::int32_t* outKeyIdx,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto* kfs = ResolveTrackKeyframesMut(next.clips[clipIdx], kind, idx);
    if (!kfs) return false;
    Anim2DTrackKeyframe entry = kf;
    entry.timeSec = std::max(0.0f, timeSec);
    int matched = -1;
    for (int i = 0; i < static_cast<int>(kfs->size()); ++i) {
        if (std::fabs((*kfs)[static_cast<std::size_t>(i)].timeSec - entry.timeSec) <= 0.005f) {
            (*kfs)[static_cast<std::size_t>(i)] = entry;
            matched = i;
            break;
        }
    }
    if (matched < 0) {
        kfs->push_back(entry);
        SortTrackKeyframes(*kfs);
        for (int i = 0; i < static_cast<int>(kfs->size()); ++i) {
            if (std::fabs((*kfs)[static_cast<std::size_t>(i)].timeSec - entry.timeSec) <= 0.005f) {
                matched = i;
                break;
            }
        }
    }
    if (outKeyIdx) *outKeyIdx = matched;
    return Anim2dCommitAsset("Upsert Track Keyframe", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::PatchTrackKeyframeAnim2D(
    std::uint32_t clipIdx,
    std::string_view kind,
    std::uint32_t idx,
    std::uint32_t kfIdx,
    const Anim2DTrackKeyframe& kf,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto* kfs = ResolveTrackKeyframesMut(next.clips[clipIdx], kind, idx);
    if (!kfs || kfIdx >= kfs->size()) return false;
    (*kfs)[kfIdx] = kf;
    (*kfs)[kfIdx].timeSec = std::max(0.0f, (*kfs)[kfIdx].timeSec);
    SortTrackKeyframes(*kfs);
    return Anim2dCommitAsset("Update Track Keyframe", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::RemoveTrackKeyframeAnim2D(
    std::uint32_t clipIdx,
    std::string_view kind,
    std::uint32_t idx,
    std::uint32_t kfIdx) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto* kfs = ResolveTrackKeyframesMut(next.clips[clipIdx], kind, idx);
    if (!kfs || kfIdx >= kfs->size()) return false;
    kfs->erase(kfs->begin() + static_cast<std::ptrdiff_t>(kfIdx));
    return Anim2dCommitAsset("Remove Track Keyframe", std::move(next));
}

// ============================================================================
// Multi-Layer State Machine, Transitions, Conditions & BlendSpace2D
// ============================================================================

bool MotionAuthoringController::Anim2dAddStateMachine(std::string_view name, std::uint32_t* outSmIdx) {
    if (!loaded_ || !anim2dAsset_) return false;
    if (anim2dAsset_->layers.empty()) {
        std::uint32_t li = 0u;
        if (!AddLayerAnim2D(name.empty() ? "Base" : name, 0u, 1.0f, true, {}, &li)) return false;
    }
    if (outSmIdx) *outSmIdx = 0u;
    return true;
}

bool MotionAuthoringController::Anim2dAddState(
    std::uint32_t layerIdx,
    std::string_view name,
    std::uint32_t clipIdx,
    std::uint8_t kind,
    std::uint32_t* outStateLocalIdx) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    auto next = *anim2dAsset_;
    auto& lay = next.layers[layerIdx];
    Anim2DSmStateDef st{};
    st.name = name.empty() ? ("State_" + std::to_string(lay.states.size() + 1u)) : std::string(name);
    st.kind = static_cast<Anim2DSmStateKind>(std::min<std::uint8_t>(kind, 5u));
    if (clipIdx < next.clips.size()) {
        st.clipName = next.clips[clipIdx].name;
    }
    st.editorX = 140.0f + static_cast<float>(lay.states.size() % 4u) * 200.0f;
    st.editorY = 100.0f + static_cast<float>(lay.states.size() / 4u) * 140.0f;
    const std::uint32_t idx = static_cast<std::uint32_t>(lay.states.size());
    lay.states.push_back(std::move(st));
    if (lay.entryState.empty() && lay.states[idx].kind == Anim2DSmStateKind::Clip) {
        lay.entryState = lay.states[idx].name;
    }
    if (!Anim2dCommitAsset("Add State", std::move(next))) return false;
    if (outStateLocalIdx) *outStateLocalIdx = idx;
    return true;
}

bool MotionAuthoringController::Anim2dPatchState(
    std::uint32_t layerIdx,
    std::uint32_t stateLocalIdx,
    std::string_view name,
    std::uint32_t clipIdx,
    std::uint8_t kind,
    bool makeEntry,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateLocalIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    auto next = *anim2dAsset_;
    auto& lay = next.layers[layerIdx];
    auto& st = lay.states[stateLocalIdx];
    const std::string oldName = st.name;
    if (!name.empty()) st.name = std::string(name);
    st.kind = static_cast<Anim2DSmStateKind>(std::min<std::uint8_t>(kind, 5u));
    if (clipIdx < next.clips.size()) {
        st.clipName = next.clips[clipIdx].name;
    }
    if (oldName != st.name) {
        if (lay.entryState == oldName) lay.entryState = st.name;
        if (next.defaultState == oldName) next.defaultState = st.name;
        for (auto& tr : lay.transitions) {
            if (tr.fromState == oldName) tr.fromState = st.name;
            if (tr.toState == oldName) tr.toState = st.name;
        }
    }
    if (makeEntry) {
        lay.entryState = st.name;
        if (layerIdx == 0u) next.defaultState = st.name;
    }
    return Anim2dCommitAsset("Update State", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::Anim2dRemoveState(std::uint32_t layerIdx, std::uint32_t stateLocalIdx) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateLocalIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    auto next = *anim2dAsset_;
    auto& lay = next.layers[layerIdx];
    const std::string removed = lay.states[stateLocalIdx].name;
    lay.states.erase(lay.states.begin() + static_cast<std::ptrdiff_t>(stateLocalIdx));
    lay.transitions.erase(
        std::remove_if(lay.transitions.begin(), lay.transitions.end(), [&removed](const Anim2DSmTransitionDef& tr) {
            return tr.fromState == removed || tr.toState == removed;
        }),
        lay.transitions.end());
    if (lay.entryState == removed) {
        lay.entryState.clear();
        for (const auto& cand : lay.states) {
            if (cand.kind == Anim2DSmStateKind::Clip ||
                cand.kind == Anim2DSmStateKind::BlendSpace2D ||
                cand.kind == Anim2DSmStateKind::Empty) {
                lay.entryState = cand.name;
                break;
            }
        }
    }
    return Anim2dCommitAsset("Remove State", std::move(next));
}

bool MotionAuthoringController::Anim2dAddStateTransition(
    std::uint32_t layerIdx,
    std::uint32_t fromStateIdx,
    std::uint32_t toStateIdx,
    float durationSec,
    std::uint32_t* outGlobalIdx) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    const auto& srcLay = anim2dAsset_->layers[layerIdx];
    if (fromStateIdx >= srcLay.states.size() || toStateIdx >= srcLay.states.size()) return false;
    auto next = *anim2dAsset_;
    auto& lay = next.layers[layerIdx];
    Anim2DSmTransitionDef tr{};
    tr.fromState = lay.states[fromStateIdx].name;
    tr.toState = lay.states[toStateIdx].name;
    tr.durationSec = std::max(0.0f, durationSec);
    std::uint32_t globalIdx = 0u;
    for (std::uint32_t l = 0u; l < layerIdx; ++l) {
        globalIdx += static_cast<std::uint32_t>(next.layers[l].transitions.size());
    }
    globalIdx += static_cast<std::uint32_t>(lay.transitions.size());
    lay.transitions.push_back(std::move(tr));
    if (!Anim2dCommitAsset("Add Transition", std::move(next))) return false;
    if (outGlobalIdx) *outGlobalIdx = globalIdx;
    return true;
}

bool MotionAuthoringController::Anim2dRemoveStateTransition(std::uint32_t transitionGlobalIdx) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    std::uint32_t cursor = 0u;
    for (auto& lay : next.layers) {
        if (transitionGlobalIdx < cursor + lay.transitions.size()) {
            lay.transitions.erase(lay.transitions.begin() + static_cast<std::ptrdiff_t>(transitionGlobalIdx - cursor));
            return Anim2dCommitAsset("Remove Transition", std::move(next));
        }
        cursor += static_cast<std::uint32_t>(lay.transitions.size());
    }
    return false;
}

bool MotionAuthoringController::Anim2dPatchTransition(
    std::uint32_t transitionGlobalIdx,
    const motion_editor_transition_patch_t& patch,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    std::uint32_t cursor = 0u;
    for (auto& lay : next.layers) {
        if (transitionGlobalIdx < cursor + lay.transitions.size()) {
            auto& tr = lay.transitions[transitionGlobalIdx - cursor];
            tr.durationSec = std::max(0.0f, patch.duration_sec);
            tr.exitTimeNormalized = std::clamp(patch.exit_time, 0.0f, 1.0f);
            tr.hasExitTime = ((patch.flags & 1u) != 0u);
            tr.canInterrupt = ((patch.flags & 4u) != 0u);
            return Anim2dCommitAsset("Update Transition", std::move(next), nullptr, std::move(mergeKey));
        }
        cursor += static_cast<std::uint32_t>(lay.transitions.size());
    }
    return false;
}

bool MotionAuthoringController::Anim2dAddInput(
    std::string_view name,
    std::uint8_t kind,
    float defaultValue,
    std::uint32_t* outInputIdx) {
    if (!loaded_ || !anim2dAsset_ || name.empty()) return false;
    auto next = *anim2dAsset_;
    for (std::uint32_t i = 0u; i < static_cast<std::uint32_t>(next.params.size()); ++i) {
        if (next.params[i].name == name) {
            if (outInputIdx) *outInputIdx = i;
            return true;
        }
    }
    Anim2DSmParamDef p{};
    p.name = std::string(name);
    p.kind = static_cast<Anim2DParamKind>(std::min<std::uint8_t>(kind, 3u));
    p.defaultValue = defaultValue;
    const std::uint32_t idx = static_cast<std::uint32_t>(next.params.size());
    next.params.push_back(std::move(p));
    if (!Anim2dCommitAsset("Add Parameter", std::move(next))) return false;
    if (outInputIdx) *outInputIdx = idx;
    return true;
}

bool MotionAuthoringController::Anim2dRemoveInput(std::uint32_t inputIdx) {
    if (!loaded_ || !anim2dAsset_ || inputIdx >= anim2dAsset_->params.size()) return false;
    auto next = *anim2dAsset_;
    const std::string removedParam = next.params[inputIdx].name;
    next.params.erase(next.params.begin() + static_cast<std::ptrdiff_t>(inputIdx));
    for (auto& lay : next.layers) {
        for (auto& tr : lay.transitions) {
            tr.conditions.erase(
                std::remove_if(tr.conditions.begin(), tr.conditions.end(),
                    [&removedParam](const Anim2DSmCondDef& c) { return c.paramName == removedParam; }),
                tr.conditions.end());
        }
        for (auto& st : lay.states) {
            if (st.blendParamX == removedParam) st.blendParamX.clear();
            if (st.blendParamY == removedParam) st.blendParamY.clear();
        }
    }
    return Anim2dCommitAsset("Remove Parameter", std::move(next));
}

bool MotionAuthoringController::Anim2dAddTransitionCondition(
    std::uint32_t transitionGlobalIdx,
    std::uint32_t inputIdx,
    std::uint8_t op,
    float threshold) {
    if (!loaded_ || !anim2dAsset_ || inputIdx >= anim2dAsset_->params.size()) return false;
    auto next = *anim2dAsset_;
    std::uint32_t cursor = 0u;
    for (auto& lay : next.layers) {
        if (transitionGlobalIdx < cursor + lay.transitions.size()) {
            Anim2DSmCondDef c{};
            c.paramName = next.params[inputIdx].name;
            c.op = static_cast<Anim2DCondOp>(std::min<std::uint8_t>(op, 6u));
            c.threshold = threshold;
            lay.transitions[transitionGlobalIdx - cursor].conditions.push_back(std::move(c));
            return Anim2dCommitAsset("Add Transition Condition", std::move(next));
        }
        cursor += static_cast<std::uint32_t>(lay.transitions.size());
    }
    return false;
}

bool MotionAuthoringController::Anim2dRemoveTransitionCondition(
    std::uint32_t transitionGlobalIdx,
    std::uint32_t condLocalIdx) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    std::uint32_t cursor = 0u;
    for (auto& lay : next.layers) {
        if (transitionGlobalIdx < cursor + lay.transitions.size()) {
            auto& conds = lay.transitions[transitionGlobalIdx - cursor].conditions;
            if (condLocalIdx >= conds.size()) return false;
            conds.erase(conds.begin() + static_cast<std::ptrdiff_t>(condLocalIdx));
            return Anim2dCommitAsset("Remove Transition Condition", std::move(next));
        }
        cursor += static_cast<std::uint32_t>(lay.transitions.size());
    }
    return false;
}

bool MotionAuthoringController::Anim2dPatchTransitionCondition(
    std::uint32_t condGlobalIdx,
    std::uint32_t inputIdx,
    std::uint8_t op,
    float threshold,
    std::string mergeKey) {
    if (!loaded_ || !anim2dAsset_ || inputIdx >= anim2dAsset_->params.size()) return false;
    auto next = *anim2dAsset_;
    std::uint32_t cursor = 0u;
    for (auto& lay : next.layers) {
        for (auto& tr : lay.transitions) {
            if (condGlobalIdx < cursor + tr.conditions.size()) {
                auto& c = tr.conditions[condGlobalIdx - cursor];
                c.paramName = next.params[inputIdx].name;
                c.op = static_cast<Anim2DCondOp>(std::min<std::uint8_t>(op, 6u));
                c.threshold = threshold;
                return Anim2dCommitAsset("Update Transition Condition", std::move(next), nullptr, std::move(mergeKey));
            }
            cursor += static_cast<std::uint32_t>(tr.conditions.size());
        }
    }
    return false;
}

void MotionAuthoringController::Anim2dSetStateGraphNodePosition(
    std::uint32_t layerIdx,
    std::uint32_t stateIdx,
    float x,
    float y) {
    stateGraphNodePositions_[MakeSmNodePosKey(layerIdx, stateIdx)] = {x, y};
    if (anim2dAsset_ && layerIdx < anim2dAsset_->layers.size() &&
        stateIdx < anim2dAsset_->layers[layerIdx].states.size()) {
        auto next = *anim2dAsset_;
        next.layers[layerIdx].states[stateIdx].editorX = x;
        next.layers[layerIdx].states[stateIdx].editorY = y;
        const std::string mKey = "Anim2D.SmNodePos." + std::to_string(layerIdx) + "." + std::to_string(stateIdx);
        (void)Anim2dCommitAsset("Move State Node", std::move(next), nullptr, mKey);
    }
}

bool MotionAuthoringController::EnsureTwoLayersAnim2D() {
    if (!loaded_ || !anim2dAsset_) return false;
    if (anim2dAsset_->layers.size() >= 2u) return true;
    if (anim2dAsset_->layers.empty()) {
        (void)AddLayerAnim2D("Base", 0u, 1.0f, true);
    }
    if (anim2dAsset_->layers.size() < 2u) {
        (void)AddLayerAnim2D("UpperBody", 1u, 1.0f, true);
    }
    return true;
}

bool MotionAuthoringController::AddLayerAnim2D(
    std::string_view name,
    std::uint8_t blendMode,
    float weight,
    bool enabled,
    const std::vector<std::string>& trackMask,
    std::uint32_t* outLayerIdx) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    Anim2DSmLayerDef lay{};
    lay.name = name.empty() ? ("Layer_" + std::to_string(next.layers.size())) : std::string(name);
    lay.blendMode = (blendMode == 0u) ? Anim2DLayerBlendMode::Override : Anim2DLayerBlendMode::Additive;
    lay.defaultWeight = std::clamp(weight, 0.0f, 1.0f);
    lay.enabled = enabled;
    lay.trackMask = trackMask;
    if (next.layers.empty() && !next.clips.empty()) {
        Anim2DSmStateDef st{};
        st.name = next.clips[0].name;
        st.kind = Anim2DSmStateKind::Clip;
        st.clipName = next.clips[0].name;
        lay.entryState = st.name;
        lay.states.push_back(std::move(st));
    } else {
        Anim2DSmStateDef emptySt{};
        emptySt.name = "Empty";
        emptySt.kind = Anim2DSmStateKind::Empty;
        lay.entryState = "Empty";
        lay.states.push_back(std::move(emptySt));
    }
    const std::uint32_t idx = static_cast<std::uint32_t>(next.layers.size());
    next.layers.push_back(std::move(lay));
    if (!Anim2dCommitAsset("Add Layer", std::move(next))) return false;
    if (outLayerIdx) *outLayerIdx = idx;
    return true;
}

bool MotionAuthoringController::RemoveLayerAnim2D(std::uint32_t layerIdx) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size() || anim2dAsset_->layers.size() <= 1u) {
        return false;
    }
    auto next = *anim2dAsset_;
    next.layers.erase(next.layers.begin() + static_cast<std::ptrdiff_t>(layerIdx));
    if (activeLayerIdx_ >= next.layers.size()) {
        activeLayerIdx_ = static_cast<std::uint32_t>(next.layers.size() - 1u);
    }
    return Anim2dCommitAsset("Remove Layer", std::move(next));
}

bool MotionAuthoringController::SetLayerConfigAnim2D(
    std::uint32_t layerIdx,
    bool enabled,
    float weight,
    std::uint8_t blendMode) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    auto next = *anim2dAsset_;
    auto& lay = next.layers[layerIdx];
    lay.enabled = enabled;
    lay.defaultWeight = std::clamp(weight, 0.0f, 1.0f);
    lay.blendMode = (blendMode == 0u) ? Anim2DLayerBlendMode::Override : Anim2DLayerBlendMode::Additive;
    return Anim2dCommitAsset("Update Layer Config", std::move(next));
}

bool MotionAuthoringController::SetLayerTrackMaskAnim2D(
    std::uint32_t layerIdx,
    const std::vector<std::string>& trackMask) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    auto next = *anim2dAsset_;
    next.layers[layerIdx].trackMask = trackMask;
    return Anim2dCommitAsset("Update Layer Track Mask", std::move(next));
}

bool MotionAuthoringController::AddBlendSpace2DStateAnim2D(
    std::uint32_t layerIdx,
    std::string_view name,
    std::string_view paramX,
    std::string_view paramY,
    float editorX,
    float editorY,
    std::uint32_t* outStateLocalIdx) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    auto next = *anim2dAsset_;
    auto& lay = next.layers[layerIdx];
    Anim2DSmStateDef st{};
    st.name = name.empty() ? "Locomotion2D" : std::string(name);
    st.kind = Anim2DSmStateKind::BlendSpace2D;
    st.blendParamX = paramX.empty() ? "MoveX" : std::string(paramX);
    st.blendParamY = paramY.empty() ? "MoveY" : std::string(paramY);
    st.editorX = editorX;
    st.editorY = editorY;
    const std::uint32_t idx = static_cast<std::uint32_t>(lay.states.size());
    lay.states.push_back(std::move(st));
    if (!Anim2dCommitAsset("Add BlendSpace2D State", std::move(next))) return false;
    if (outStateLocalIdx) *outStateLocalIdx = idx;
    return true;
}

bool MotionAuthoringController::SetBlendSpace2DParamsAnim2D(
    std::uint32_t layerIdx,
    std::uint32_t stateIdx,
    std::string_view paramX,
    std::string_view paramY) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    auto next = *anim2dAsset_;
    auto& st = next.layers[layerIdx].states[stateIdx];
    st.blendParamX = std::string(paramX);
    st.blendParamY = std::string(paramY);
    return Anim2dCommitAsset("Update BlendSpace2D Params", std::move(next));
}

bool MotionAuthoringController::AddOrPatchBlendPoint2DAnim2D(
    std::uint32_t layerIdx,
    std::uint32_t stateIdx,
    std::int32_t pointIdx,
    std::string_view clipName,
    float x,
    float y,
    bool flipX) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    auto next = *anim2dAsset_;
    auto& pts = next.layers[layerIdx].states[stateIdx].blendPoints;
    Anim2DBlendPoint2D bp{};
    bp.clipName = std::string(clipName);
    bp.x = x;
    bp.y = y;
    bp.flipX = flipX;
    if (pointIdx >= 0 && static_cast<std::size_t>(pointIdx) < pts.size()) {
        pts[static_cast<std::size_t>(pointIdx)] = std::move(bp);
    } else {
        pts.push_back(std::move(bp));
    }
    return Anim2dCommitAsset("Update BlendPoint2D", std::move(next));
}

bool MotionAuthoringController::RemoveBlendPoint2DAnim2D(
    std::uint32_t layerIdx,
    std::uint32_t stateIdx,
    std::uint32_t pointIdx) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    if (pointIdx >= anim2dAsset_->layers[layerIdx].states[stateIdx].blendPoints.size()) return false;
    auto next = *anim2dAsset_;
    auto& pts = next.layers[layerIdx].states[stateIdx].blendPoints;
    pts.erase(pts.begin() + static_cast<std::ptrdiff_t>(pointIdx));
    return Anim2dCommitAsset("Remove BlendPoint2D", std::move(next));
}

bool MotionAuthoringController::ApplyBlendSpace2DPresetAnim2D(
    std::uint32_t layerIdx,
    std::uint32_t stateIdx,
    std::uint8_t presetKind) {
    if (!loaded_ || !anim2dAsset_ || layerIdx >= anim2dAsset_->layers.size()) return false;
    if (stateIdx >= anim2dAsset_->layers[layerIdx].states.size()) return false;
    auto next = *anim2dAsset_;
    auto& pts = next.layers[layerIdx].states[stateIdx].blendPoints;
    const std::string fallbackClip = next.clips.empty() ? std::string("Idle") : next.clips[0].name;
    pts.clear();
    if (presetKind == 2u) {
        pts.push_back({fallbackClip, 1.0f, 0.0f, false});
        pts.push_back({fallbackClip, -1.0f, 0.0f, true});
    } else if (presetKind == 1u) {
        const float d = 0.70710678f;
        pts.push_back({fallbackClip, 0.0f, 1.0f, false});
        pts.push_back({fallbackClip, d, d, false});
        pts.push_back({fallbackClip, 1.0f, 0.0f, false});
        pts.push_back({fallbackClip, d, -d, false});
        pts.push_back({fallbackClip, 0.0f, -1.0f, false});
        pts.push_back({fallbackClip, -d, -d, true});
        pts.push_back({fallbackClip, -1.0f, 0.0f, true});
        pts.push_back({fallbackClip, -d, d, true});
    } else {
        pts.push_back({fallbackClip, 0.0f, 1.0f, false});
        pts.push_back({fallbackClip, 1.0f, 0.0f, false});
        pts.push_back({fallbackClip, 0.0f, -1.0f, false});
        pts.push_back({fallbackClip, -1.0f, 0.0f, true});
    }
    return Anim2dCommitAsset("Apply BlendSpace2D Preset", std::move(next));
}

// ============================================================================
// Anim2D v4 Pro Authoring Wrappers (Delegated to Anim2DV4AuthoringService)
// ============================================================================

bool MotionAuthoringController::UpsertVisualCurveKeyAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    Anim2DCurveChannel channel,
    const Anim2DCurveKey& key,
    std::string mergeKey,
    std::int32_t replaceKeyIndex) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::UpsertVisualCurveKey(next, clipIdx, vtIdx, channel, key, replaceKeyIndex)) return false;
    return Anim2dCommitAsset("Edit Curve Key", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::RemoveVisualCurveKeyAnim2D(
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    Anim2DCurveChannel channel,
    std::uint32_t keyIdx) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::RemoveVisualCurveKey(next, clipIdx, vtIdx, channel, keyIdx)) return false;
    return Anim2dCommitAsset("Remove Curve Key", std::move(next));
}

bool MotionAuthoringController::UpsertRootMotionKeyAnim2D(
    std::uint32_t clipIdx,
    Anim2DCurveChannel channel,
    const Anim2DCurveKey& key,
    std::string mergeKey,
    std::int32_t replaceKeyIndex) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::UpsertRootMotionKey(next, clipIdx, channel, key, replaceKeyIndex)) return false;
    return Anim2dCommitAsset("Edit Root Motion Key", std::move(next), nullptr, std::move(mergeKey));
}

bool MotionAuthoringController::RemoveRootMotionKeyAnim2D(
    std::uint32_t clipIdx,
    Anim2DCurveChannel channel,
    std::uint32_t keyIdx) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::RemoveRootMotionKey(next, clipIdx, channel, keyIdx)) return false;
    return Anim2dCommitAsset("Remove Root Motion Key", std::move(next));
}

bool MotionAuthoringController::BulkAlignTrackPivotsAnim2D(
    std::uint32_t clipIdx, std::uint32_t vtIdx, float pivotX, float pivotY) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::BulkAlignTrackPivots(next, clipIdx, vtIdx, pivotX, pivotY)) return false;
    return Anim2dCommitAsset("Bulk Align Track Pivots", std::move(next));
}

bool MotionAuthoringController::BulkOffsetTrackFramesAnim2D(
    std::uint32_t clipIdx, std::uint32_t vtIdx, float deltaX, float deltaY) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::BulkOffsetTrackFrames(next, clipIdx, vtIdx, deltaX, deltaY)) return false;
    return Anim2dCommitAsset("Bulk Offset Track Frames", std::move(next));
}

bool MotionAuthoringController::BulkRetimeClipAnim2D(std::uint32_t clipIdx, float timeScale) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::BulkRetimeClip(next, clipIdx, timeScale)) return false;
    return Anim2dCommitAsset("Bulk Retime Clip", std::move(next));
}

bool MotionAuthoringController::BulkRetimeRangeAnim2D(
    std::uint32_t clipIdx, float rangeStartSec, float rangeEndSec, float timeScale) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::BulkRetimeRange(next, clipIdx, rangeStartSec, rangeEndSec, timeScale)) return false;
    return Anim2dCommitAsset("Retime Range", std::move(next));
}

std::vector<aero_engine::anim2d::Anim2DFiredAudio> MotionAuthoringController::ConsumePendingPreviewAudiosAnim2D() {
    std::vector<aero_engine::anim2d::Anim2DFiredAudio> out;
    out.swap(anim2dPendingPreviewAudios_);
    return out;
}

bool MotionAuthoringController::UpsertSkinSlotOverrideAnim2D(
    std::string_view skinName, const Anim2DSkinOverride& ov) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::UpsertSkinSlotOverride(next, skinName, ov)) return false;
    return Anim2dCommitAsset("Update Skin Override", std::move(next));
}

bool MotionAuthoringController::RemoveSkinSlotOverrideAnim2D(
    std::string_view skinName, std::string_view slotName) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::RemoveSkinSlotOverride(next, skinName, slotName)) return false;
    return Anim2dCommitAsset("Remove Skin Override", std::move(next));
}

bool MotionAuthoringController::AddSubStateMachineAnim2D(
    std::uint32_t layerIdx,
    std::string_view name,
    std::string_view entryChildName,
    std::string_view initialClipName,
    float editorX,
    float editorY,
    std::uint32_t* outSubSmIdx) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::AddSubStateMachine(
            next, layerIdx, name, entryChildName, initialClipName, editorX, editorY, outSubSmIdx)) {
        return false;
    }
    return Anim2dCommitAsset("Add Sub-State Machine", std::move(next));
}

bool MotionAuthoringController::AddBlendSpace1DAnim2D(
    std::uint32_t layerIdx,
    std::string_view name,
    std::string_view paramX,
    float editorX,
    float editorY,
    std::uint32_t* outStateIdx) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::AddBlendSpace1D(next, layerIdx, name, paramX, editorX, editorY, outStateIdx)) {
        return false;
    }
    return Anim2dCommitAsset("Add BlendSpace1D", std::move(next));
}

bool MotionAuthoringController::PatchTransitionV4Anim2D(
    std::uint32_t layerIdx,
    std::uint32_t transitionLocalIdx,
    float fadeSec,
    std::int32_t priority,
    Anim2DInterruptSource interruptSource,
    bool hasExitTime,
    float exitTimeNormalized) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::PatchTransitionV4(
            next, layerIdx, transitionLocalIdx, fadeSec, priority, interruptSource, hasExitTime, exitTimeNormalized)) {
        return false;
    }
    return Anim2dCommitAsset("Update Transition v4", std::move(next));
}

bool MotionAuthoringController::AddWindowConditionAnim2D(
    std::uint32_t layerIdx,
    std::uint32_t transitionLocalIdx,
    Anim2DWindowKind kind,
    std::string_view tag) {
    if (!loaded_ || !anim2dAsset_) return false;
    auto next = *anim2dAsset_;
    if (!Anim2DV4AuthoringService::AddWindowConditionToTransition(next, layerIdx, transitionLocalIdx, kind, tag)) {
        return false;
    }
    return Anim2dCommitAsset("Add Window Condition", std::move(next));
}

bool MotionAuthoringController::SetRuntimeLayerWeightAnim2D(std::uint32_t layerIdx, float weight) {
    if (!loaded_ || !anim2dRuntime_ || !anim2dInstance_.IsValid()) return false;
    return anim2dRuntime_->SetLayerWeight(anim2dInstance_, layerIdx, weight);
}

bool MotionAuthoringController::SetClipV4PropsAnim2D(
    std::uint32_t clipIdx, float explicitDurationSec, bool hasRootMotion) {
    if (!loaded_ || !anim2dAsset_ || clipIdx >= anim2dAsset_->clips.size()) return false;
    auto next = *anim2dAsset_;
    auto& c = next.clips[clipIdx];
    c.explicitDurationSec = std::max(0.0f, explicitDurationSec);
    c.hasRootMotion = hasRootMotion;
    return Anim2dCommitAsset("Update Clip v4 Properties '" + c.name + "'", std::move(next));
}

void MotionAuthoringController::SetAnim2dWorkArea(bool enabled, float startSec, float endSec) {
    anim2dWorkArea_.enabled = enabled;
    anim2dWorkArea_.startSec = std::max(0.0f, startSec);
    anim2dWorkArea_.endSec = std::max(anim2dWorkArea_.startSec, endSec);
}

void MotionAuthoringController::BeginAnim2dLiveDrag() {
    if (!loaded_ || !anim2dAsset_ || liveDragActive_) return;
    anim2dLiveDragBefore_ = std::make_shared<Anim2DControllerAsset>(*anim2dAsset_);
    liveDragActive_ = true;
}

void MotionAuthoringController::EndAnim2dLiveDrag(std::string description) {
    if (!liveDragActive_) return;
    liveDragActive_ = false;
    if (!anim2dLiveDragBefore_ || !anim2dAsset_) {
        anim2dLiveDragBefore_.reset();
        return;
    }
    auto before = std::move(anim2dLiveDragBefore_);
    auto afterCopy = *anim2dAsset_;
    (void)Anim2dCommitAsset(std::move(description), std::move(afterCopy), std::move(before));
}

} // namespace aero_studio
