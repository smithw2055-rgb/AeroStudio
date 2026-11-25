#include "aero_studio/editors/SequencerEditorController.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <sstream>

namespace aero_studio {

namespace {

constexpr double kKeyTimeEpsilon = 1e-4;

class SequencerClipSnapshotCommand final : public IEditorCommand {
public:
    SequencerClipSnapshotCommand(
        std::string description,
        aero_engine::SequencerClip beforeClip,
        aero_engine::SequencerClip afterClip,
        std::function<void(const aero_engine::SequencerClip&)> applyFn,
        std::string mergeKey = {})
        : description_(std::move(description)),
          before_(std::move(beforeClip)),
          after_(std::move(afterClip)),
          applyFn_(std::move(applyFn)),
          mergeKey_(std::move(mergeKey)) {}

    bool Execute() override {
        if (!applyFn_) return false;
        applyFn_(after_);
        return true;
    }

    void Undo() override {
        if (applyFn_) {
            applyFn_(before_);
        }
    }

    [[nodiscard]] std::string Description() const override { return description_; }
    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }

    bool TryMergeWith(const IEditorCommand& newerCmd) override {
        if (mergeKey_.empty() || newerCmd.MergeKey() != mergeKey_) return false;
        const auto* other = dynamic_cast<const SequencerClipSnapshotCommand*>(&newerCmd);
        if (!other) return false;
        after_ = other->after_;
        return true;
    }

private:
    std::string description_;
    aero_engine::SequencerClip before_;
    aero_engine::SequencerClip after_;
    std::function<void(const aero_engine::SequencerClip&)> applyFn_;
    std::string mergeKey_;
};

void SortFloatKeys(std::vector<aero_engine::FloatKeyframe>& keys) {
    std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) {
        return a.time < b.time;
    });
}

void UpsertFloatKeyInTrack(
    aero_engine::FloatCurveTrack& track,
    double time,
    float value,
    float inTangent,
    float outTangent,
    aero_engine::KeyframeInterpMode mode,
    bool preserveExistingTangents) {
    const double clampedTime = std::max(0.0, time);
    for (auto& k : track.keys) {
        if (std::fabs(k.time - clampedTime) <= kKeyTimeEpsilon) {
            k.time = clampedTime;
            k.value = value;
            k.mode = mode;
            if (!preserveExistingTangents) {
                k.inTangent = inTangent;
                k.outTangent = outTangent;
            }
            return;
        }
    }
    aero_engine::FloatKeyframe nk{};
    nk.time = clampedTime;
    nk.value = value;
    nk.inTangent = inTangent;
    nk.outTangent = outTangent;
    nk.mode = mode;
    track.keys.push_back(nk);
    SortFloatKeys(track.keys);
}

} // namespace

SequencerEditorController::SequencerEditorController(EditorTransactionBus& transactionBus)
    : transactionBus_(transactionBus) {
    player_.SetClip(&clip_);
}

void SequencerEditorController::NewClip(std::string name, double durationSeconds, bool looping) {
    clip_ = aero_engine::SequencerClip{};
    clip_.SetName(std::move(name));
    clip_.SetDuration(durationSeconds);
    clip_.SetLooping(looping);
    activeFilePath_.clear();
    currentTime_ = 0.0;
    player_.SetClip(&clip_);
}

bool SequencerEditorController::LoadFromText(std::string_view text, std::string* outError) {
    aero_engine::SequencerClip parsed;
    if (!parsed.ParseFromText(text, outError)) {
        return false;
    }
    for (auto& ft : parsed.floatTracks) {
        SortFloatKeys(ft.keys);
    }
    clip_ = std::move(parsed);
    currentTime_ = 0.0;
    player_.SetClip(&clip_);
    return true;
}

bool SequencerEditorController::LoadFromFile(const std::filesystem::path& path, std::string* outError) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        if (outError) *outError = "Failed to open sequencer clip: " + path.string();
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    if (!LoadFromText(ss.str(), outError)) {
        return false;
    }
    activeFilePath_ = path;
    return true;
}

std::string SequencerEditorController::SerializeToText() const {
    return clip_.SerializeToText();
}

bool SequencerEditorController::SaveToFile(const std::filesystem::path& path, std::string* outError) const {
    const std::filesystem::path target = path.empty() ? activeFilePath_ : path;
    if (target.empty()) {
        if (outError) *outError = "No target path specified for saving sequencer clip";
        return false;
    }
    std::error_code ec;
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
    }
    std::ofstream ofs(target, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        if (outError) *outError = "Failed to open sequencer clip for writing: " + target.string();
        return false;
    }
    const std::string text = SerializeToText();
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!ofs.good()) {
        if (outError) *outError = "Failed while writing sequencer clip: " + target.string();
        return false;
    }
    return true;
}

void SequencerEditorController::SetCurrentTime(double timeSeconds) noexcept {
    currentTime_ = std::clamp(timeSeconds, 0.0, clip_.Duration());
    player_.Seek(currentTime_, nullptr, nullptr);
}

void SequencerEditorController::Seek(
    double timeSeconds,
    aero_engine::SceneDocument* editDoc,
    aero_engine::EngineWorld* liveWorld) {
    currentTime_ = std::clamp(timeSeconds, 0.0, clip_.Duration());
    player_.Seek(currentTime_, editDoc, liveWorld);
}

std::size_t SequencerEditorController::Advance(
    double deltaSeconds,
    aero_engine::SceneDocument* editDoc,
    aero_engine::EngineWorld* liveWorld,
    std::vector<std::string>* outFiredEventNames) {
    const std::size_t fired = player_.Advance(deltaSeconds, editDoc, liveWorld, outFiredEventNames);
    currentTime_ = player_.CurrentTime();
    return fired;
}

bool SequencerEditorController::SetClipDuration(double durationSeconds) {
    const aero_engine::SequencerClip before = clip_;
    aero_engine::SequencerClip after = clip_;
    after.SetDuration(durationSeconds);
    return CommitClipChange("Set Clip Duration", before, after);
}

bool SequencerEditorController::SetClipLooping(bool looping) {
    const aero_engine::SequencerClip before = clip_;
    aero_engine::SequencerClip after = clip_;
    after.SetLooping(looping);
    return CommitClipChange("Set Clip Looping", before, after);
}

int SequencerEditorController::FindFloatTrackIndex(
    std::uint64_t entityId,
    std::string_view propPath) const noexcept {
    for (std::size_t i = 0; i < clip_.floatTracks.size(); ++i) {
        const auto& tr = clip_.floatTracks[i];
        if (tr.targetEntityId == entityId && tr.componentPropPath == propPath) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

bool SequencerEditorController::AddOrUpdateFloatKey(
    std::uint64_t entityId,
    std::string_view propPath,
    double time,
    float value,
    aero_engine::KeyframeInterpMode interpMode,
    std::string mergeKey) {
    if (propPath.empty()) return false;

    const aero_engine::SequencerClip before = clip_;
    aero_engine::SequencerClip after = clip_;

    const double clampedTime = std::max(0.0, time);
    if (clampedTime > after.Duration()) {
        after.SetDuration(clampedTime);
    }

    aero_engine::FloatCurveTrack* track = nullptr;
    for (auto& ft : after.floatTracks) {
        if (ft.targetEntityId == entityId && ft.componentPropPath == propPath) {
            track = &ft;
            break;
        }
    }
    if (!track) {
        aero_engine::FloatCurveTrack newTrack{};
        newTrack.targetEntityId = entityId;
        newTrack.componentPropPath = std::string(propPath);
        after.floatTracks.push_back(std::move(newTrack));
        track = &after.floatTracks.back();
    }

    UpsertFloatKeyInTrack(*track, clampedTime, value, 0.0f, 0.0f, interpMode, /*preserveExistingTangents=*/true);

    return CommitClipChange(
        "Keyframe " + std::string(propPath),
        before,
        after,
        std::move(mergeKey));
}

bool SequencerEditorController::DeleteFloatKey(std::size_t trackIdx, std::size_t keyIdx) {
    if (trackIdx >= clip_.floatTracks.size()) return false;
    if (keyIdx >= clip_.floatTracks[trackIdx].keys.size()) return false;

    const aero_engine::SequencerClip before = clip_;
    aero_engine::SequencerClip after = clip_;
    auto& keys = after.floatTracks[trackIdx].keys;
    keys.erase(keys.begin() + static_cast<std::ptrdiff_t>(keyIdx));

    return CommitClipChange("Delete Keyframe", before, after);
}

bool SequencerEditorController::MoveFloatKey(
    std::size_t trackIdx,
    std::size_t keyIdx,
    double newTime,
    float newValue,
    std::string mergeKey) {
    if (trackIdx >= clip_.floatTracks.size()) return false;
    if (keyIdx >= clip_.floatTracks[trackIdx].keys.size()) return false;

    const aero_engine::SequencerClip before = clip_;
    aero_engine::SequencerClip after = clip_;

    const double clampedTime = std::max(0.0, newTime);
    if (clampedTime > after.Duration()) {
        after.SetDuration(clampedTime);
    }

    auto& key = after.floatTracks[trackIdx].keys[keyIdx];
    key.time = clampedTime;
    key.value = newValue;
    SortFloatKeys(after.floatTracks[trackIdx].keys);

    return CommitClipChange("Move Keyframe", before, after, std::move(mergeKey));
}

bool SequencerEditorController::SetKeyTangents(
    std::size_t trackIdx,
    std::size_t keyIdx,
    float inTangent,
    float outTangent,
    aero_engine::KeyframeInterpMode mode,
    std::string mergeKey) {
    if (trackIdx >= clip_.floatTracks.size()) return false;
    if (keyIdx >= clip_.floatTracks[trackIdx].keys.size()) return false;

    const aero_engine::SequencerClip before = clip_;
    aero_engine::SequencerClip after = clip_;
    auto& key = after.floatTracks[trackIdx].keys[keyIdx];
    key.inTangent = inTangent;
    key.outTangent = outTangent;
    key.mode = mode;

    return CommitClipChange("Set Key Tangents", before, after, std::move(mergeKey));
}

std::size_t SequencerEditorController::CopyKeys(
    std::size_t trackIdx,
    const std::vector<std::size_t>& keyIndices) {
    std::vector<std::pair<std::size_t, std::size_t>> pairs;
    pairs.reserve(keyIndices.size());
    for (const std::size_t ki : keyIndices) {
        pairs.emplace_back(trackIdx, ki);
    }
    return CopyKeys(pairs);
}

std::size_t SequencerEditorController::CopyKeys(
    const std::vector<std::pair<std::size_t, std::size_t>>& trackAndKeyIndices) {
    clipboard_.clear();
    double minTime = std::numeric_limits<double>::infinity();

    struct RawSelection {
        std::uint64_t entityId = 0u;
        std::string propPath;
        aero_engine::FloatKeyframe key{};
    };
    std::vector<RawSelection> picked;
    picked.reserve(trackAndKeyIndices.size());

    for (const auto& [ti, ki] : trackAndKeyIndices) {
        if (ti >= clip_.floatTracks.size()) continue;
        const auto& tr = clip_.floatTracks[ti];
        if (ki >= tr.keys.size()) continue;
        const auto& k = tr.keys[ki];
        minTime = std::min(minTime, k.time);
        picked.push_back(RawSelection{tr.targetEntityId, tr.componentPropPath, k});
    }

    if (picked.empty()) return 0u;

    clipboard_.reserve(picked.size());
    for (const auto& item : picked) {
        KeyframeClipboardEntry entry{};
        entry.entityId = item.entityId;
        entry.componentPropPath = item.propPath;
        entry.relativeTime = item.key.time - minTime;
        entry.value = item.key.value;
        entry.inTangent = item.key.inTangent;
        entry.outTangent = item.key.outTangent;
        entry.mode = item.key.mode;
        clipboard_.push_back(std::move(entry));
    }
    return clipboard_.size();
}

std::size_t SequencerEditorController::PasteKeysAt(double targetTime) {
    if (clipboard_.empty()) return 0u;

    const aero_engine::SequencerClip before = clip_;
    aero_engine::SequencerClip after = clip_;

    const double baseTime = std::max(0.0, targetTime);
    std::size_t pastedCount = 0u;
    for (const auto& entry : clipboard_) {
        const double t = std::max(0.0, baseTime + entry.relativeTime);
        if (t > after.Duration()) {
            after.SetDuration(t);
        }

        aero_engine::FloatCurveTrack* track = nullptr;
        for (auto& ft : after.floatTracks) {
            if (ft.targetEntityId == entry.entityId && ft.componentPropPath == entry.componentPropPath) {
                track = &ft;
                break;
            }
        }
        if (!track) {
            aero_engine::FloatCurveTrack newTrack{};
            newTrack.targetEntityId = entry.entityId;
            newTrack.componentPropPath = entry.componentPropPath;
            after.floatTracks.push_back(std::move(newTrack));
            track = &after.floatTracks.back();
        }

        UpsertFloatKeyInTrack(
            *track,
            t,
            entry.value,
            entry.inTangent,
            entry.outTangent,
            entry.mode,
            /*preserveExistingTangents=*/false);
        ++pastedCount;
    }

    if (!CommitClipChange("Paste Keyframes", before, after)) {
        return 0u;
    }
    return pastedCount;
}

bool SequencerEditorController::AddSpriteKey(
    std::uint64_t entityId,
    double time,
    std::string spritePath) {
    if (spritePath.empty()) return false;

    const aero_engine::SequencerClip before = clip_;
    aero_engine::SequencerClip after = clip_;

    const double clampedTime = std::max(0.0, time);
    if (clampedTime > after.Duration()) {
        after.SetDuration(clampedTime);
    }

    aero_engine::SpriteSequenceTrack* track = nullptr;
    for (auto& st : after.spriteTracks) {
        if (st.targetEntityId == entityId) {
            track = &st;
            break;
        }
    }
    if (!track) {
        aero_engine::SpriteSequenceTrack nt{};
        nt.targetEntityId = entityId;
        after.spriteTracks.push_back(std::move(nt));
        track = &after.spriteTracks.back();
    }

    bool updated = false;
    for (auto& k : track->keys) {
        if (std::fabs(k.time - clampedTime) <= kKeyTimeEpsilon) {
            k.spritePath = spritePath;
            updated = true;
            break;
        }
    }
    if (!updated) {
        track->keys.push_back(aero_engine::SpriteFrameKey{clampedTime, std::move(spritePath)});
        std::stable_sort(track->keys.begin(), track->keys.end(), [](const auto& a, const auto& b) {
            return a.time < b.time;
        });
    }

    return CommitClipChange("Add Sprite Key", before, after);
}

bool SequencerEditorController::AddHitboxWindow(
    std::uint64_t entityId,
    double startTime,
    double endTime,
    bool active) {
    const double s = std::max(0.0, startTime);
    const double e = std::max(s, endTime);

    const aero_engine::SequencerClip before = clip_;
    aero_engine::SequencerClip after = clip_;

    if (e > after.Duration()) {
        after.SetDuration(e);
    }

    aero_engine::HitboxToggleTrack* track = nullptr;
    for (auto& ht : after.hitboxTracks) {
        if (ht.targetEntityId == entityId) {
            track = &ht;
            break;
        }
    }
    if (!track) {
        aero_engine::HitboxToggleTrack nt{};
        nt.targetEntityId = entityId;
        after.hitboxTracks.push_back(std::move(nt));
        track = &after.hitboxTracks.back();
    }

    track->windows.push_back(aero_engine::HitboxWindowKey{s, e, active});
    std::stable_sort(track->windows.begin(), track->windows.end(), [](const auto& a, const auto& b) {
        return a.startTime < b.startTime;
    });

    return CommitClipChange("Add Hitbox Window", before, after);
}

bool SequencerEditorController::AddScriptEventKey(
    double time,
    std::uint64_t targetEntityId,
    std::string scriptTypeName,
    std::string methodName,
    std::string stringArg) {
    if (methodName.empty()) return false;

    const aero_engine::SequencerClip before = clip_;
    aero_engine::SequencerClip after = clip_;

    const double clampedTime = std::max(0.0, time);
    if (clampedTime > after.Duration()) {
        after.SetDuration(clampedTime);
    }

    after.eventKeys.push_back(aero_engine::ScriptEventKey{
        clampedTime,
        targetEntityId,
        std::move(scriptTypeName),
        std::move(methodName),
        std::move(stringArg)});
    std::stable_sort(after.eventKeys.begin(), after.eventKeys.end(), [](const auto& a, const auto& b) {
        return a.time < b.time;
    });

    return CommitClipChange("Add Script Event Key", before, after);
}

bool SequencerEditorController::OnPropertyMutated(
    std::uint64_t entityId,
    std::string_view propPath,
    float newFloatVal) {
    if (!autoKeyEnabled_ || propPath.empty()) {
        return false;
    }

    aero_engine::KeyframeInterpMode mode = aero_engine::KeyframeInterpMode::Linear;
    const int idx = FindFloatTrackIndex(entityId, propPath);
    if (idx >= 0 && !clip_.floatTracks[static_cast<std::size_t>(idx)].keys.empty()) {
        mode = clip_.floatTracks[static_cast<std::size_t>(idx)].keys.back().mode;
    }

    return AddOrUpdateFloatKey(
        entityId,
        propPath,
        currentTime_,
        newFloatVal,
        mode,
        "Sequencer.AutoKey." + std::to_string(entityId) + "." + std::string(propPath));
}

bool SequencerEditorController::SampleTrackCurvePoints(
    std::size_t trackIdx,
    std::size_t sampleCount,
    std::vector<double>& outTimes,
    std::vector<float>& outValues) const {
    outTimes.clear();
    outValues.clear();

    if (trackIdx >= clip_.floatTracks.size() || sampleCount == 0u) {
        return false;
    }
    const auto& tr = clip_.floatTracks[trackIdx];
    if (tr.keys.empty()) {
        return false;
    }

    double tStart = tr.keys.front().time;
    double tEnd = tr.keys.back().time;
    if (tr.keys.size() == 1u || tEnd <= tStart + 1e-9) {
        tStart = 0.0;
        tEnd = clip_.Duration();
    }
    return SampleTrackCurveRange(trackIdx, tStart, tEnd, sampleCount, outTimes, outValues);
}

bool SequencerEditorController::SampleTrackCurveRange(
    std::size_t trackIdx,
    double startTime,
    double endTime,
    std::size_t sampleCount,
    std::vector<double>& outTimes,
    std::vector<float>& outValues) const {
    outTimes.clear();
    outValues.clear();

    if (trackIdx >= clip_.floatTracks.size() || sampleCount == 0u) {
        return false;
    }
    const auto& tr = clip_.floatTracks[trackIdx];
    if (tr.keys.empty()) {
        return false;
    }

    if (endTime < startTime) {
        std::swap(startTime, endTime);
    }

    outTimes.reserve(sampleCount);
    outValues.reserve(sampleCount);

    if (sampleCount == 1u) {
        outTimes.push_back(startTime);
        outValues.push_back(tr.Evaluate(startTime));
        return true;
    }

    const double span = endTime - startTime;
    const double denom = static_cast<double>(sampleCount - 1u);
    for (std::size_t i = 0; i < sampleCount; ++i) {
        const double t = startTime + span * (static_cast<double>(i) / denom);
        outTimes.push_back(t);
        outValues.push_back(tr.Evaluate(t));
    }
    return true;
}

bool SequencerEditorController::ComputeKeyTangentHandles(
    std::size_t trackIdx,
    std::size_t keyIdx,
    BezierTangentHandles& outHandles) const noexcept {
    if (trackIdx >= clip_.floatTracks.size()) return false;
    const auto& keys = clip_.floatTracks[trackIdx].keys;
    if (keyIdx >= keys.size()) return false;

    const auto& k = keys[keyIdx];
    const double prevSpan = (keyIdx > 0u)
        ? std::max(0.05, (k.time - keys[keyIdx - 1u].time) / 3.0)
        : 0.15;
    const double nextSpan = (keyIdx + 1u < keys.size())
        ? std::max(0.05, (keys[keyIdx + 1u].time - k.time) / 3.0)
        : 0.15;

    outHandles.keyTime = k.time;
    outHandles.keyValue = k.value;
    outHandles.inHandleTime = k.time - prevSpan;
    outHandles.inHandleValue = k.value - k.inTangent * static_cast<float>(prevSpan);
    outHandles.outHandleTime = k.time + nextSpan;
    outHandles.outHandleValue = k.value + k.outTangent * static_cast<float>(nextSpan);
    return true;
}

bool SequencerEditorController::CommitClipChange(
    std::string description,
    const aero_engine::SequencerClip& beforeClip,
    const aero_engine::SequencerClip& afterClip,
    std::string mergeKey) {
    return transactionBus_.Commit(std::make_unique<SequencerClipSnapshotCommand>(
        std::move(description),
        beforeClip,
        afterClip,
        [this](const aero_engine::SequencerClip& nextClip) { ApplyClipWithoutHistory(nextClip); },
        std::move(mergeKey)));
}

void SequencerEditorController::ApplyClipWithoutHistory(const aero_engine::SequencerClip& nextClip) {
    clip_ = nextClip;
    currentTime_ = std::clamp(currentTime_, 0.0, clip_.Duration());
}

} // namespace aero_studio
