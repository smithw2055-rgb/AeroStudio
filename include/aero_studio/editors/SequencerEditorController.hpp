#pragma once

#include "aero_studio/editors/TimelineClip.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace aero_studio {

struct KeyframeClipboardEntry {
    std::uint64_t entityId = 0u;
    std::string componentPropPath;
    double relativeTime = 0.0;
    float value = 0.0f;
    float inTangent = 0.0f;
    float outTangent = 0.0f;
    KeyframeInterpMode mode = KeyframeInterpMode::Linear;
};

struct BezierTangentHandles {
    double keyTime = 0.0;
    float keyValue = 0.0f;
    double inHandleTime = 0.0;
    float inHandleValue = 0.0f;
    double outHandleTime = 0.0;
    float outHandleValue = 0.0f;
};

struct KeyframeRef {
    std::size_t trackIdx = 0;
    std::size_t keyIdx = 0;
};

class SequencerEditorController {
public:
    explicit SequencerEditorController(EditorTransactionBus& transactionBus);

    // Clip lifecycle & .aseq persistence
    void NewClip(std::string name = "UntitledClip", double durationSeconds = 2.0, bool looping = false);
    bool LoadFromText(std::string_view text, std::string* outError = nullptr);
    bool LoadFromFile(const std::filesystem::path& path, std::string* outError = nullptr);
    [[nodiscard]] std::string SerializeToText() const;
    bool SaveToFile(const std::filesystem::path& path = {}, std::string* outError = nullptr) const;

    [[nodiscard]] const TimelineClip& Clip() const noexcept { return clip_; }
    [[nodiscard]] const std::filesystem::path& ActiveFilePath() const noexcept { return activeFilePath_; }

    // Playhead & preview playback
    void SetCurrentTime(double timeSeconds) noexcept;
    void Seek(
        double timeSeconds,
        const TimelineSampleSinkFn& onSample = {});
    void Play() noexcept { player_.Play(); }
    void Pause() noexcept { player_.Pause(); }
    void Stop() noexcept { player_.Stop(); currentTime_ = 0.0; }
    std::size_t Advance(
        double deltaSeconds,
        const TimelineSampleSinkFn& onSample = {},
        std::vector<std::string>* outFiredEventNames = nullptr);
    [[nodiscard]] double CurrentTime() const noexcept { return currentTime_; }
    [[nodiscard]] bool IsPlaying() const noexcept { return player_.IsPlaying(); }

    // Clip metadata mutations (Undoable)
    bool SetClipDuration(double durationSeconds);
    bool SetClipLooping(bool looping);

    // Undoable Float Curve Track mutations via EditorTransactionBus
    bool AddFloatTrack(
        std::uint64_t entityId,
        std::string_view propPath,
        std::size_t* outTrackIdx = nullptr);
    bool AddOrUpdateFloatKey(
        std::uint64_t entityId,
        std::string_view propPath,
        double time,
        float value,
        KeyframeInterpMode interpMode = KeyframeInterpMode::Linear,
        std::string mergeKey = {});
    bool DeleteFloatKey(std::size_t trackIdx, std::size_t keyIdx);
    bool DeleteFloatKeys(const std::vector<KeyframeRef>& keys);
    bool MoveFloatKey(
        std::size_t trackIdx,
        std::size_t keyIdx,
        double newTime,
        float newValue,
        std::string mergeKey = {});
    bool MoveFloatKeys(
        const std::vector<KeyframeRef>& keys,
        double deltaTime,
        float deltaValue,
        std::string mergeKey = {},
        std::vector<KeyframeRef>* outRemappedKeys = nullptr);
    bool BeginKeyDrag(std::vector<KeyframeRef> keys);
    bool UpdateKeyDrag(double deltaTime, float deltaValue);
    bool EndKeyDrag();
    void CancelKeyDrag();
    [[nodiscard]] bool IsKeyDragActive() const noexcept { return keyDragActive_; }
    [[nodiscard]] const std::vector<KeyframeRef>& RemappedDragKeys() const noexcept { return remappedDragKeys_; }
    [[nodiscard]] std::vector<KeyframeRef> RemapFromDragStart(const std::vector<KeyframeRef>& startKeys) const;
    bool SetKeyTangents(
        std::size_t trackIdx,
        std::size_t keyIdx,
        float inTangent,
        float outTangent,
        KeyframeInterpMode mode = KeyframeInterpMode::CubicBezier,
        std::string mergeKey = {});
    bool SetKeyTangentFromHandle(
        std::size_t trackIdx,
        std::size_t keyIdx,
        bool isOutHandle,
        double handleTime,
        float handleValue,
        std::string mergeKey = {});

    // Clipboard Copy / Paste (multi-key single Undo transaction)
    std::size_t CopyKeys(std::size_t trackIdx, const std::vector<std::size_t>& keyIndices);
    std::size_t CopyKeys(const std::vector<std::pair<std::size_t, std::size_t>>& trackAndKeyIndices);
    std::size_t PasteKeysAt(double targetTime);
    [[nodiscard]] const std::vector<KeyframeClipboardEntry>& Clipboard() const noexcept { return clipboard_; }

    // Undoable Sprite / Hitbox / Script Event track mutations
    bool AddSpriteKey(std::uint64_t entityId, double time, std::string spritePath);
    bool DeleteSpriteKey(std::size_t spriteTrackIdx, std::size_t keyIdx);
    bool MoveSpriteKey(
        std::size_t spriteTrackIdx,
        std::size_t keyIdx,
        double newTime,
        std::string mergeKey = {});
    bool AddHitboxWindow(std::uint64_t entityId, double startTime, double endTime, bool active = true);
    bool DeleteHitboxWindow(std::size_t hitboxTrackIdx, std::size_t windowIdx);
    bool MoveHitboxWindow(
        std::size_t hitboxTrackIdx,
        std::size_t windowIdx,
        double newStartTime,
        double newEndTime,
        std::string mergeKey = {});
    bool AddScriptEventKey(
        double time,
        std::uint64_t targetEntityId,
        std::string scriptTypeName,
        std::string methodName,
        std::string stringArg = {});
    bool DeleteScriptEventKey(std::size_t eventKeyIdx);
    bool MoveScriptEventKey(
        std::size_t eventKeyIdx,
        double newTime,
        std::string mergeKey = {});

    // Auto-Key Recording Mode
    void SetAutoKeyEnabled(bool enabled) noexcept { autoKeyEnabled_ = enabled; }
    [[nodiscard]] bool IsAutoKeyEnabled() const noexcept { return autoKeyEnabled_; }
    bool OnPropertyMutated(
        std::uint64_t entityId,
        std::string_view propPath,
        float newFloatVal);

    // Bezier Curve Sampler & Tangent Handle computation for CustomDrawElement UI
    bool SampleTrackCurvePoints(
        std::size_t trackIdx,
        std::size_t sampleCount,
        std::vector<double>& outTimes,
        std::vector<float>& outValues) const;
    bool SampleTrackCurveRange(
        std::size_t trackIdx,
        double startTime,
        double endTime,
        std::size_t sampleCount,
        std::vector<double>& outTimes,
        std::vector<float>& outValues) const;
    [[nodiscard]] bool ComputeKeyTangentHandles(
        std::size_t trackIdx,
        std::size_t keyIdx,
        BezierTangentHandles& outHandles) const noexcept;

    [[nodiscard]] int FindFloatTrackIndex(std::uint64_t entityId, std::string_view propPath) const noexcept;

private:
    bool CommitClipChange(
        std::string description,
        const TimelineClip& beforeClip,
        const TimelineClip& afterClip,
        std::string mergeKey = {});
    void ApplyClipWithoutHistory(const TimelineClip& nextClip);

    EditorTransactionBus& transactionBus_;
    TimelineClip clip_{};
    TimelinePlayer player_{};
    std::filesystem::path activeFilePath_;
    double currentTime_ = 0.0;
    bool autoKeyEnabled_ = false;
    std::vector<KeyframeClipboardEntry> clipboard_;
    bool keyDragActive_ = false;
    TimelineClip dragStartClip_{};
    std::vector<KeyframeRef> dragKeys_;
    std::vector<KeyframeRef> remappedDragKeys_;
    std::unordered_map<std::size_t, std::vector<std::size_t>> dragTrackOldToNew_;
};

} // namespace aero_studio
