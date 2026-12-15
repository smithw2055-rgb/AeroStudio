#include "SessionInternal.hpp"
#include "MotionValueCurve.hpp"
#include "aero_studio/motion/MotionVectorExport.hpp"
#include "aero_studio/publish/MotionBundlePublisher.hpp"
#include "TilemapReplayUiScope.hpp"
#include "aero/render/ImageDecoders.hpp"
#include "aero/render/UIResourceStore.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <shobjidl.h>
#ifdef GetObject
#undef GetObject
#endif
#ifdef DrawText
#undef DrawText
#endif
#ifdef PlaySound
#undef PlaySound
#endif
#endif

namespace aero_studio {

using namespace detail;

namespace {

#include "MotionExportBitmap.inl"

} // namespace

std::vector<KeyframeRef> StudioWorkbenchSession::ParseSequencerKeyframeRefs(const EditorCommandPayload& payload) const {
    std::vector<KeyframeRef> out;
    std::string spec = payload.GetExtraString("keys");
    if (spec.empty()) spec = payload.textPayload;
    if (!spec.empty()) {
        std::size_t pos = 0u;
        while (pos < spec.size()) {
            const std::size_t sep = spec.find_first_of(";,", pos);
            const std::string item = spec.substr(pos, sep == std::string::npos ? std::string::npos : sep - pos);
            const std::size_t colon = item.find(':');
            if (colon != std::string::npos) {
                const std::size_t ti = static_cast<std::size_t>(std::max(0, std::atoi(item.substr(0u, colon).c_str())));
                const std::size_t ki = static_cast<std::size_t>(std::max(0, std::atoi(item.substr(colon + 1u).c_str())));
                out.push_back(KeyframeRef{ti, ki});
            } else if (!item.empty() && std::isdigit(static_cast<unsigned char>(item.front()))) {
                const std::size_t ki = static_cast<std::size_t>(std::max(0, std::atoi(item.c_str())));
                out.push_back(KeyframeRef{activeSequencerTrackIdx_, ki});
            }
            if (sep == std::string::npos) break;
            pos = sep + 1u;
        }
    }
    if (out.empty() && payload.extras.count("keyIdx")) {
        const std::size_t ti = static_cast<std::size_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(activeSequencerTrackIdx_))));
        const std::size_t ki = static_cast<std::size_t>(std::max<std::int64_t>(0, payload.GetExtraInt("keyIdx", 0)));
        out.push_back(KeyframeRef{ti, ki});
    }
    if (out.empty()) {
        out = selectedSequencerKeys_;
    }
    return out;
}

void StudioWorkbenchSession::RegisterMotionAndSequencerCommands() {
    auto reg = [this](std::string id, EditorCommandHandler fn) {
        RegisterCommandHandler(std::move(id), std::move(fn));
    };
    auto pruneSelectedSequencerKeys = [this]() { PruneSelectedSequencerKeys(); };

    // Sequencer Commands (auto-routes to MotionAuthoringController when in Motion mode)
    reg("seq_play", [this](const EditorCommandPayload&) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            motionEditor_.Play();
            SyncMotionPlaybackTickToUi();
            return true;
        }
        sequencerEditor_.Play();
        SyncSequencerToUi();
        return true;
    });
    reg("seq_pause", [this](const EditorCommandPayload&) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            motionEditor_.Pause();
            SyncMotionPlaybackTickToUi();
            return true;
        }
        sequencerEditor_.Pause();
        SyncSequencerToUi();
        return true;
    });
    reg("seq_stop", [this](const EditorCommandPayload&) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            motionEditor_.Stop();
            SyncMotionPlaybackTickToUi();
            (void)RenderMotionViewportAndPublishTexture();
            return true;
        }
        sequencerEditor_.Stop();
        ClearTimelinePreview();
        SyncInspectorToUi();
        SyncSequencerToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    auto seqSeekHandler = [this](const EditorCommandPayload& payload) {
        const float seekT = payload.extras.count("timeSec")
            ? static_cast<float>(payload.GetExtraDouble("timeSec", payload.sequencerTime))
            : payload.sequencerTime;
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const bool ok = motionEditor_.ScrubActiveClip(seekT, nullptr);
            if (ok) {
                SyncMotionPlaybackTickToUi();
                (void)RenderMotionViewportAndPublishTexture();
            }
            return ok;
        }
        const float targetTime = std::clamp(
            seekT, 0.0f, static_cast<float>(sequencerEditor_.Clip().Duration()));
        sequencerEditor_.Seek(
            static_cast<double>(targetTime),
            [this](std::uint64_t eid, std::string_view path, float val) {
                ApplyTimelinePreviewSample(eid, path, val);
            });
        SyncInspectorToUi();
        SyncSequencerToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        return true;
    };
    reg("seq_seek", seqSeekHandler);
    reg("seq_scrub", seqSeekHandler);
    auto addPosXKeyHandler = [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            if (tracks.empty()) return false;
            std::uint32_t trLocal = std::min<std::uint32_t>(
                motionEditor_.ActiveLocalTrackIndex(), static_cast<std::uint32_t>(tracks.size() - 1u));
            if (motionEditor_.IsAnim2d() && payload.extras.count("trackIndex")) {
                trLocal = static_cast<std::uint32_t>(std::clamp<std::int64_t>(
                    payload.GetExtraInt("trackIndex", 0), 0, static_cast<std::int64_t>(tracks.size() - 1u)));
            }
            const auto& tr = tracks[trLocal];
            const float tSec = payload.extras.count("timeSec")
                ? static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime()))
                : motionEditor_.CurrentTime();
            using P = aero::motion::MotionPropTarget;
            const auto prop = static_cast<P>(tr.propTarget);
            if (!motionEditor_.IsAnim2d() && (prop == P::FillColor || prop == P::StrokeColor || prop == P::StrokeWidth)) {
                if (IsMotionNodeLocked(tr.targetNodeIndex) || motionEditor_.IsPlaying()) return false;
                if (payload.extras.count("timeSec") && !motionEditor_.ScrubActiveClip(tSec)) return false;
                const auto appearance = motionEditor_.GetVectorAppearance(tr.targetNodeIndex, true);
                const auto argb = prop == P::FillColor ? appearance.fillArgb : appearance.strokeArgb;
                const float width = payload.extras.count("value") ? payload.floatVal : appearance.strokeWidth;
                if (!motionEditor_.EditVectorAppearance(tr.targetNodeIndex, prop, width, argb, true)) return false;
                motionScrubForceSeek_ = true;
                SyncMotionToUi();
                SyncDocumentTabsToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                return true;
            }
            float val = payload.floatVal;
            if (!payload.extras.count("value") && payload.floatVal == 0.0f) {
                const auto existingKeys = motionEditor_.GetTrackKeyframes(tr.globalIndex);
                if (!existingKeys.empty()) {
                    val = existingKeys.back().scalarValue;
                    for (const auto& ek : existingKeys) {
                        if (ek.timeSec <= tSec + 1e-4f) val = ek.scalarValue;
                    }
                }
            }
            motion_editor_keyframe_t kf{};
            kf.time_sec = std::max(0.0f, tSec);
            kf.scalar_value = val;
            kf.interp_kind = static_cast<std::uint8_t>(payload.GetExtraInt("interpKind", 0));
            std::uint32_t addedGlobal = 0u;
            const bool ok = motionEditor_.AddKeyframe(tr.globalIndex, kf, &addedGlobal);
            if (ok) {
                if (motionEditor_.IsAnim2d() && trLocal == 0u) {
                    const std::uint32_t insertedFr = addedGlobal & 0xFFFu;
                    (void)motionEditor_.ScrubActiveClip(
                        motionEditor_.Anim2dFrameStartTime(motionEditor_.ActiveClipIndex(), insertedFr), nullptr);
                }
                transactionBus_.BreakCoalesceChain();
                SyncMotionToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
            return ok;
        }
        std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        std::string propPath = !payload.propPath.empty() ? payload.propPath : std::string("Transform/Position.X");
        float val = payload.floatVal;
        bool hasVal = payload.extras.count("value") || payload.floatVal != 0.0f;
        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        if ((eid == 0u || payload.extras.count("trackIdx") || payload.GetExtraBool("useActiveTrack", false)) && !tracks.empty()) {
            const std::size_t trIdx = payload.extras.count("trackIdx")
                ? static_cast<std::size_t>(std::clamp<std::int64_t>(
                    payload.GetExtraInt("trackIdx", 0), 0, static_cast<std::int64_t>(tracks.size() - 1u)))
                : std::min<std::size_t>(activeSequencerTrackIdx_, tracks.size() - 1u);
            eid = tracks[trIdx].targetEntityId;
            propPath = tracks[trIdx].componentPropPath;
            if (!hasVal && !tracks[trIdx].keys.empty()) {
                val = tracks[trIdx].Evaluate(sequencerEditor_.CurrentTime());
                hasVal = true;
            }
            if (!hasVal) {
                const std::size_t slash = propPath.find('/');
                if (slash == std::string::npos) return false;
                const std::string authored = schemaDoc_.GetPropertyValue(eid, propPath.substr(0u, slash), propPath.substr(slash + 1u));
                char* end = nullptr;
                val = std::strtof(authored.c_str(), &end);
                if (end == authored.c_str() || *end != '\0' || !std::isfinite(val)) return false;
                hasVal = true;
            }
        }
        if (eid == 0u && !hasVal) return false;
        if (!hasVal) {
            StudioVec3 pos{};
            if (FindNodeLocalPosition(eid, pos)) {
                val = pos.x;
            }
        }
        const bool ok = sequencerEditor_.AddOrUpdateFloatKey(
            eid,
            propPath,
            sequencerEditor_.CurrentTime(),
            val,
            KeyframeInterpMode::Linear);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncSequencerToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    };
    reg("seq_add_key_pos_x", addPosXKeyHandler);
    reg("seq_add_key", [this, addPosXKeyHandler](const EditorCommandPayload& payload) {
        EditorCommandPayload keyPayload = payload;
        if (keyPayload.entityId == 0u && keyPayload.propPath.empty()) keyPayload.SetExtraBool("useActiveTrack", true);
        const bool ok = addPosXKeyHandler(keyPayload);
        if (ok) {
            if (activeEditorMode_ == EditorContextMode::Sequencer) SyncSequencerContextInspectorToUi();
            SyncDocumentTabsToUi();
        }
        return ok;
    });
    reg("motion_add_key", [this, addPosXKeyHandler](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        if (activeEditorMode_ != EditorContextMode::Motion) {
            activeEditorMode_ = EditorContextMode::Motion;
        }
        return addPosXKeyHandler(payload);
    });
    const auto canBindSeqTrack = [this]() {
        return !ActiveRuntimeBridge().IsRunning() && !activeSequencerPath_.empty() &&
            activeDocumentRelPath_ == RelativeProjectPath(activeSequencerPath_);
    };
    // The UI offers exactly these transform channels, never synthetic Custom.* paths.
    const auto seqTransformTrackMask = [this]() {
        // Bits follow XYZ for position, rotation and scale.
        return projectSettings_.defaultRenderMode == "2D"
            ? ((1u << 0u) | (1u << 1u) | (1u << 5u) | (1u << 6u) | (1u << 7u))
            : 0x1ffu;
    };
    reg("seq_choose_track_for_entity", [this, canBindSeqTrack, seqTransformTrackMask](const EditorCommandPayload& payload) {
        if (!canBindSeqTrack()) return false;
        const auto entity = payload.entityId == 0u ? selectedEntityId_ : payload.entityId;
        const auto root = appHost_.RootScriptObject();
        const auto* node = schemaDoc_.FindTreeNode(entity);
        if (!node || !root.valid()) return false;
        const std::string name = node->name;
        const std::string clip = activeDocumentRelPath_;
        return appHost_.InvokeScriptMethod(root, "HostOpenSequencerTrackPicker",
            {aero::UnifiedValue{static_cast<std::int64_t>(entity)},
             aero::UnifiedValue{aero::StringValue{std::string_view{name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{clip}}},
             aero::UnifiedValue{static_cast<std::int64_t>(seqTransformTrackMask())}}, nullptr);
    });
    reg("seq_bind_track", [this, canBindSeqTrack, seqTransformTrackMask](const EditorCommandPayload& payload) {
        if (!canBindSeqTrack() || payload.assetPath != activeDocumentRelPath_ ||
            !schemaDoc_.NodeExists(payload.entityId)) return false;
        static constexpr std::string_view paths[] = {
            "Transform/Position.X", "Transform/Position.Y", "Transform/Position.Z",
            "Transform/Rotation.X", "Transform/Rotation.Y", "Transform/Rotation.Z",
            "Transform/Scale.X", "Transform/Scale.Y", "Transform/Scale.Z"
        };
        for (std::size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
            if (paths[i] == payload.propPath && (seqTransformTrackMask() & (1u << i)) != 0u) {
                const auto existed = sequencerEditor_.FindFloatTrackIndex(payload.entityId, payload.propPath) >= 0;
                std::size_t trackIndex = 0u;
                if (!sequencerEditor_.AddFloatTrack(payload.entityId, payload.propPath, &trackIndex)) return false;
                activeSequencerTrackIdx_ = trackIndex;
                selectedSequencerKeys_.clear();
                transactionBus_.BreakCoalesceChain();
                SyncSequencerToUi();
                SyncSequencerContextInspectorToUi();
                SyncUndoHistoryToUi();
                SyncDocumentTabsToUi();
                SyncStatusBarToUi();
                const std::string message = std::string(existed ? "Selected existing track: " : "Bound track: ") + payload.propPath;
                if (const auto root = appHost_.RootScriptObject(); root.valid()) {
                    (void)appHost_.InvokeScriptMethod(root, "HostShowViewportToast",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{message}}}});
                }
                return true;
            }
        }
        return false;
    });
    reg("seq_add_track", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const auto nodes = motionEditor_.GetNodes();
            if (nodes.empty()) return false;
            std::uint32_t targetNode = payload.extras.count("nodeIndex")
                ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("nodeIndex", 0)))
                : motionEditor_.SelectedNodeIndex();
            if (targetNode >= nodes.size()) {
                targetNode = (nodes.size() > 1u) ? 1u : 0u;
            }
            const std::uint32_t clipIdx = motionEditor_.ActiveClipIndex();
            const auto tracks = motionEditor_.GetClipTracks(clipIdx);
            std::uint16_t propTarget = static_cast<std::uint16_t>(
                std::max<std::int64_t>(0, payload.GetExtraInt("propTarget", 0)));
            if (propTarget == 0u) {
                const bool targetIsSlot = (targetNode < nodes.size() && nodes[targetNode].kind == 4u);
                static constexpr std::uint16_t kMotionPropCandidatesDefault[] = {1u, 2u, 3u, 4u, 5u, 8u, 11u, 40u};
                static constexpr std::uint16_t kMotionPropCandidatesSlot[] = {40u, 1u, 2u, 3u, 4u, 5u, 8u, 11u};
                const std::uint16_t* cands = targetIsSlot ? kMotionPropCandidatesSlot : kMotionPropCandidatesDefault;
                constexpr std::size_t kCandCount = 8u;
                for (std::size_t ci = 0u; ci < kCandCount; ++ci) {
                    const std::uint16_t cand = cands[ci];
                    const bool used = std::any_of(tracks.begin(), tracks.end(), [&](const MotionTrackView& t) {
                        return t.targetNodeIndex == targetNode && t.propTarget == cand;
                    });
                    if (!used) {
                        propTarget = cand;
                        break;
                    }
                }
                if (propTarget == 0u) {
                    for (std::uint32_t ni = 0u; ni < static_cast<std::uint32_t>(nodes.size()); ++ni) {
                        for (std::size_t ci = 0u; ci < kCandCount; ++ci) {
                            const std::uint16_t cand = cands[ci];
                            const bool used = std::any_of(tracks.begin(), tracks.end(), [&](const MotionTrackView& t) {
                                return t.targetNodeIndex == ni && t.propTarget == cand;
                            });
                            if (!used) {
                                targetNode = ni;
                                propTarget = cand;
                                break;
                            }
                        }
                        if (propTarget != 0u) break;
                    }
                }
                if (propTarget == 0u) propTarget = targetIsSlot ? 40u : 1u;
            }
            std::uint32_t newGlobalIdx = MOTION_EDITOR_INVALID_INDEX;
            if (!motionEditor_.AddTrack(clipIdx, targetNode, propTarget, &newGlobalIdx)) {
                return false;
            }
            const auto updatedTracks = motionEditor_.GetClipTracks(clipIdx);
            for (const auto& t : updatedTracks) {
                if (t.globalIndex == newGlobalIdx) {
                    (void)motionEditor_.SelectLocalTrack(t.localIndex);
                    break;
                }
            }
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
            return true;
        }
        std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        const auto& existingTracks = sequencerEditor_.Clip().floatTracks;
        if (eid == 0u) {
            if (!existingTracks.empty()) {
                eid = existingTracks.front().targetEntityId;
            } else {
                std::vector<bridge::SchemaTreeNode> tree;
                schemaDoc_.EnumerateTreeNodes(tree);
                eid = tree.empty() ? 1u : tree.front().nodeId;
            }
        }
        std::string propPath = !payload.propPath.empty() ? payload.propPath : payload.GetExtraString("propPath");
        if (propPath.empty()) {
            static constexpr const char* kSeqPropCandidates[] = {
                "Transform/Position.X",
                "Transform/Position.Y",
                "Transform/Position.Z",
                "Transform/Rotation.X",
                "Transform/Rotation.Y",
                "Transform/Rotation.Z",
                "Transform/Scale.X",
                "Transform/Scale.Y",
                "Transform/Scale.Z"
            };
            for (const char* cand : kSeqPropCandidates) {
                if (sequencerEditor_.FindFloatTrackIndex(eid, cand) < 0) {
                    propPath = cand;
                    break;
                }
            }
            if (propPath.empty()) {
                propPath = "Transform/Custom." + std::to_string(existingTracks.size() + 1u);
            }
        }
        std::size_t newIdx = 0u;
        if (!sequencerEditor_.AddFloatTrack(eid, propPath, &newIdx)) {
            return false;
        }
        activeSequencerTrackIdx_ = newIdx;
        transactionBus_.BreakCoalesceChain();
        SyncSequencerToUi();
        SyncSequencerContextInspectorToUi();
        SyncUndoHistoryToUi();
        SyncDocumentTabsToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("motion_toggle_autokey", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        motionEditor_.SetAutoKeyEnabled(!motionEditor_.IsAutoKeyEnabled());
        SyncMotionTimelineToUi();
        AppendConsoleLog(
            ConsoleSeverity::Info,
            "Motion",
            motionEditor_.IsAutoKeyEnabled() ? "Motion Auto-Key Recording ENABLED" : "Motion Auto-Key Recording DISABLED");
        return true;
    });
    reg("seq_toggle_autokey", [this](const EditorCommandPayload&) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            motionEditor_.SetAutoKeyEnabled(!motionEditor_.IsAutoKeyEnabled());
            SyncMotionTimelineToUi();
            AppendConsoleLog(
                ConsoleSeverity::Info,
                "Motion",
                motionEditor_.IsAutoKeyEnabled() ? "Motion Auto-Key Recording ENABLED" : "Motion Auto-Key Recording DISABLED");
            return true;
        }
        sequencerEditor_.SetAutoKeyEnabled(!sequencerEditor_.IsAutoKeyEnabled());
        SyncSequencerToUi();
        AppendConsoleLog(
            ConsoleSeverity::Info,
            "Sequencer",
            sequencerEditor_.IsAutoKeyEnabled() ? "Auto-Key Recording ENABLED" : "Auto-Key Recording DISABLED");
        return true;
    });
    reg("animation_toggle_rec", [this](const EditorCommandPayload& payload) {
        auto resolveRecTarget = [&payload](bool current) -> bool {
            if (payload.extras.count("enabled") > 0u) {
                return payload.GetExtraBool("enabled", !current);
            }
            if (payload.extras.count("hasBoolVal") > 0u) {
                return payload.boolVal;
            }
            if (payload.boolVal) {
                return true;
            }
            return !current;
        };
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const bool next = resolveRecTarget(motionEditor_.IsAutoKeyEnabled());
            motionEditor_.SetAutoKeyEnabled(next);
            SyncMotionToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(
                ConsoleSeverity::Info,
                "Motion",
                next ? "Motion Auto-Key Recording ENABLED" : "Motion Auto-Key Recording DISABLED");
            return true;
        }
        if (activeEditorMode_ == EditorContextMode::Xaml) {
            xamlStoryboardRecEnabled_ = resolveRecTarget(xamlStoryboardRecEnabled_);
            SyncStatusBarToUi();
            AppendConsoleLog(
                ConsoleSeverity::Info,
                "XAML",
                xamlStoryboardRecEnabled_ ? "XAML Storyboard Recording ENABLED" : "XAML Storyboard Recording DISABLED");
            return true;
        }
        const bool next = resolveRecTarget(sequencerEditor_.IsAutoKeyEnabled());
        sequencerEditor_.SetAutoKeyEnabled(next);
        SyncSequencerToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(
            ConsoleSeverity::Info,
            "Sequencer",
            next ? "Auto-Key Recording ENABLED" : "Auto-Key Recording DISABLED");
        return true;
    });
    reg("seq_add_event", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const std::uint32_t clipIdx = motionEditor_.ActiveClipIndex();
            motion_editor_event_key_t ev{};
            ev.time_sec = payload.extras.count("timeSec")
                ? static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime()))
                : motionEditor_.CurrentTime();
            ev.event_id = static_cast<std::int32_t>(payload.GetExtraInt("eventId", 1));
            ev.int_arg = static_cast<std::int32_t>(payload.GetExtraInt("intArg", 0));
            ev.float_arg = static_cast<float>(payload.GetExtraDouble("floatArg", 0.0));
            const std::string evName = !payload.textPayload.empty() ? payload.textPayload : "OnMotionEvent";
            std::snprintf(ev.name, sizeof(ev.name), "%s", evName.c_str());
            const std::string evArg = payload.GetExtraString("stringArg");
            std::snprintf(ev.string_arg, sizeof(ev.string_arg), "%s", evArg.c_str());
            const bool ok = motionEditor_.AddEventKey(clipIdx, ev, nullptr);
            if (ok) {
                transactionBus_.BreakCoalesceChain();
                SyncMotionToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                AppendConsoleLog(ConsoleSeverity::Info, "Motion", "Added motion event key: " + evName);
            }
            return ok;
        }
        std::string scriptType = "Script";
        std::string methodName = "OnSequenceEvent";
        if (selectedEntityId_ != 0u) {
            if (const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_)) {
                for (const auto& cid : tn->attachedCardIds) {
                    if (cid.find("::") != std::string::npos || cid.find('.') != std::string::npos) {
                        scriptType = cid;
                        break;
                    }
                }
            }
        }
        if (!payload.textPayload.empty()) {
            const std::size_t sep = payload.textPayload.find("::");
            if (sep != std::string::npos) {
                scriptType = payload.textPayload.substr(0u, sep);
                methodName = payload.textPayload.substr(sep + 2u);
            } else {
                methodName = payload.textPayload;
            }
        }
        const bool ok = sequencerEditor_.AddScriptEventKey(
            sequencerEditor_.CurrentTime(), selectedEntityId_, scriptType, methodName, {});
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncSequencerToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Sequencer", "Added event key: " + scriptType + "::" + methodName);
        }
        return ok;
    });
    reg("seq_save", [this](const EditorCommandPayload&) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            return SaveActiveMotion(nullptr);
        }
        return SaveActiveSequencer(nullptr);
    });
    reg("seq_toggle_cam_lock", [this](const EditorCommandPayload&) {
        seqStageCamLocked_ = !seqStageCamLocked_;
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetSequencerStageState",
                {aero::UnifiedValue{aero::StringValue{std::string_view{sequencerEditor_.Clip().Name()}}},
                 aero::UnifiedValue{seqStageCamLocked_},
                 aero::UnifiedValue{sequencerEditor_.IsPlaying()}});
        }
        return true;
    });

    auto parseKeyframeRefs = [this](const EditorCommandPayload& payload) -> std::vector<KeyframeRef> {
        return ParseSequencerKeyframeRefs(payload);
    };

    reg("seq_select_track", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const int idx = static_cast<int>(payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(std::lround(payload.floatVal))));
            const bool ok = motionEditor_.SelectLocalTrack(static_cast<std::uint32_t>(std::max(0, idx)));
            SyncMotionToUi();
            return ok;
        }
        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        if (tracks.empty()) return false;
        const int idx = static_cast<int>(payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(std::lround(payload.floatVal))));
        activeSequencerTrackIdx_ = static_cast<std::size_t>(std::clamp(idx, 0, static_cast<int>(tracks.size()) - 1));
        selectedSequencerKeys_.clear();
        SyncSequencerToUi();
        return true;
    });

    // AeroMotion Authoring Commands (backed by MotionAuthoringController / MotionEditor_* C99 LivePatch ABI)
    reg("motion_open", [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty()) return false;
        std::filesystem::path target = U8Path(payload.assetPath);
        if (const auto* rec = assetDb_.FindByRelativePath(payload.assetPath)) {
            target = rec->absolutePath;
        } else if (!target.is_absolute() && !assetDb_.ProjectRoot().empty()) {
            target = assetDb_.ProjectRoot() / target;
        }
        return OpenMotionAssetFile(target, true);
    });
    reg("motion_play", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        if (motionEditor_.IsScrubPoseActive()) {
            const auto clips = motionEditor_.GetClips();
            const std::uint32_t clipIdx = motionEditor_.ScrubClipIndex();
            if (clipIdx < clips.size() && clips[clipIdx].loopMode == 0u &&
                clips[clipIdx].durationSec > 1e-4f &&
                motionEditor_.CurrentTime() >= clips[clipIdx].durationSec - 1e-4f) {
                (void)motionEditor_.ScrubClip(clipIdx, 0.0f, nullptr);
            }
            motionScrubForceSeek_ = true;
        }
        motionEditor_.Play();
        SyncMotionScrubNodePlayback(false);
        SyncMotionPlaybackTickToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_pause", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        motionEditor_.Pause();
        SyncMotionScrubNodePlayback(false);
        SyncMotionPlaybackTickToUi();
        return true;
    });
    reg("motion_stop", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        motionEditor_.Stop();
        motionScrubForceSeek_ = true;
        SyncMotionScrubNodePlayback(true);
        SyncMotionPlaybackTickToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_scrub", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t clipIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(motionEditor_.ActiveClipIndex()))));
        const float targetTime = payload.extras.count("timeSec")
            ? static_cast<float>(payload.GetExtraDouble("timeSec", 0.0))
            : ((payload.sequencerTime != 0.0f || payload.floatVal == 0.0f)
                ? payload.sequencerTime
                : payload.floatVal);
        const std::uint32_t prevFrame = motionEditor_.IsAnim2d()
            ? motionEditor_.Anim2dFrameIndexAtTime(clipIdx, motionEditor_.CurrentTime())
            : 0u;
        motionScrubForceSeek_ = true;
        const bool ok = motionEditor_.ScrubClip(clipIdx, targetTime, nullptr);
        if (ok) {
            SyncMotionPlaybackTickToUi();
            if (motionEditor_.IsAnim2d() &&
                motionEditor_.Anim2dFrameIndexAtTime(clipIdx, motionEditor_.CurrentTime()) != prevFrame) {
                SyncInspectorToUi();
            } else if (!motionEditor_.IsAnim2d() && motionStageMode_ == MotionStageMode::Animate) {
                const auto paint = motionEditor_.GetVectorAppearance(motionEditor_.SelectedNodeIndex(), false);
                if (paint.hasFill || paint.hasStroke) SyncInspectorToUi();
            }
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_select_clip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t clipIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        motionScrubForceSeek_ = true;
        const bool ok = motionEditor_.SelectClip(clipIdx);
        if (ok) {
            if (motionEditor_.IsAnim2d() && !payload.GetExtraBool("keepStage", false)) {
                motionStageMode_ = MotionStageMode::Animate;
                anim2dCanvasKind_ = "clip";
                anim2dSelectedFocusKind_ = "clip";
                inspectorShowingMotionState_ = false;
            }
            SyncMotionToUi();
            SyncMotionPlaybackTickToUi();
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_select_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t trackIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("trackIndex", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        const bool ok = motionEditor_.SelectLocalTrack(trackIdx);
        if (ok) SyncMotionToUi();
        return ok;
    });
    reg("motion_select_layer", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t layerIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        const bool ok = motionEditor_.SelectLayer(layerIdx);
        if (ok) SyncMotionToUi();
        return ok;
    });
    reg("motion_set_input", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::string name = !payload.propPath.empty() ? payload.propPath : payload.GetExtraString("name");
        bool ok = false;
        if (!name.empty()) {
            ok = motionEditor_.SetInputFloatByName(name, payload.floatVal);
        } else {
            const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("inputIndex", 0)));
            ok = motionEditor_.SetInputFloat(idx, payload.floatVal);
        }
        if (ok) {
            SyncMotionToUi();
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_fire_trigger", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::string name = !payload.signalName.empty() ? payload.signalName : payload.textPayload;
        bool ok = false;
        if (!name.empty()) {
            ok = motionEditor_.FireTriggerByName(name);
        } else {
            const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("inputIndex", 0)));
            ok = motionEditor_.FireTrigger(idx);
        }
        if (ok) {
            (void)motionEditor_.Step(1.0f / 60.0f, nullptr);
            SyncMotionToUi();
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_force_state", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t layerIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t selFallback = (motionEditor_.SelectedStateIndex() != MOTION_EDITOR_INVALID_INDEX)
            ? motionEditor_.SelectedStateIndex()
            : 0u;
        const std::uint32_t stateIdx = payload.extras.count("stateIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("stateIndex", 0)))
            : selFallback;
        const float blendSec = static_cast<float>(payload.GetExtraDouble("blendSec", 0.15));
        const bool ok = motionEditor_.ForceStateTransition(layerIdx, stateIdx, blendSec);
        if (ok) {
            SyncMotionToUi();
            SyncMotionPlaybackTickToUi();
        }
        return ok;
    });
    reg("motion_move_value_curve_keys", [this,parseKeyframeRefs](const EditorCommandPayload& payload) {
        if (activeEditorMode_!=EditorContextMode::Motion || motionStageMode_!=MotionStageMode::Animate ||
            !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d() || motionEditor_.IsPlaying() ||
            motionEditor_.IsLiveDragActive()) return false;
        const auto clip=motionEditor_.ActiveClipIndex();
        if (payload.GetExtraInt("clipIndex",-1)!=clip) return false;
        const auto refs=parseKeyframeRefs(payload);
        const auto tracks=motionEditor_.GetClipTracks(clip);
        std::vector<std::pair<std::uint32_t,std::uint32_t>> keys,remapped;
        for (const auto& r:refs) {
            if (r.trackIdx>=tracks.size() || r.keyIdx>UINT32_MAX || !IsMotionValueCurve(tracks[r.trackIdx]) ||
                IsMotionNodeLocked(tracks[r.trackIdx].targetNodeIndex)) return false;
            keys.emplace_back(static_cast<std::uint32_t>(r.trackIdx),static_cast<std::uint32_t>(r.keyIdx));
        }
        if (!motionEditor_.MoveValueCurveKeys(clip,keys,static_cast<float>(payload.GetExtraDouble("dt",0.0)),remapped))
            return false;
        selectedSequencerKeys_.clear();
        for (const auto& r:remapped) selectedSequencerKeys_.push_back(KeyframeRef{r.first,r.second});
        transactionBus_.BreakCoalesceChain();
        motionScrubForceSeek_=true;
        (void)motionEditor_.ScrubActiveClip(motionEditor_.CurrentTime());
        SyncMotionToUi();
        SyncDocumentTabsToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("motion_edit_value_curve", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Motion || motionStageMode_ != MotionStageMode::Animate ||
            !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d() || motionEditor_.IsPlaying() ||
            motionEditor_.IsLiveDragActive()) return false;
        const auto clip = motionEditor_.ActiveClipIndex();
        if (payload.GetExtraInt("clipIndex", -1) != clip) return false;
        const auto tracks = motionEditor_.GetClipTracks(clip);
        const auto ti = static_cast<std::size_t>(payload.GetExtraInt("trackIndex", -1));
        if (ti >= tracks.size()) return false;
        const auto& track = tracks[ti];
        if (!IsMotionValueCurve(track) || IsMotionNodeLocked(track.targetNodeIndex)) return false;
        const auto keys = motionEditor_.GetTrackKeyframes(track.globalIndex);
        const auto ref = payload.GetExtraInt("keyIndex", -1);
        if (ref < -1 || (ref >= 0 && static_cast<std::size_t>(ref) >= keys.size())) return false;
        constexpr float eps = 1e-4f;
        if (ref >= 0 && payload.extras.count("expectedTime")) {
            const auto expected = payload.GetExtraDouble("expectedTime", -1.0);
            if (!std::isfinite(expected) || std::abs(expected - keys[ref].timeSec) > eps) return false;
        }
        if (payload.GetExtraBool("remove", false)) {
            if (ref < 0 || !motionEditor_.RemoveKeyframe(track.globalIndex, static_cast<std::uint32_t>(ref))) return false;
            selectedSequencerKeys_.clear();
        } else {
            const auto clips = motionEditor_.GetClips();
            if (clip >= clips.size()) return false;
            const double inputTime = payload.GetExtraDouble("time", motionEditor_.CurrentTime());
            const double inputValue = payload.GetExtraDouble("value", payload.floatVal);
            if (!std::isfinite(inputTime) || !std::isfinite(inputValue) || std::abs(inputValue) > 1e6) return false;
            const float time = std::clamp(static_cast<float>(inputTime), 0.0f, std::max(0.0f, clips[clip].durationSec));
            float value = static_cast<float>(inputValue);
            using P = aero::motion::MotionPropTarget;
            const auto prop = static_cast<P>(track.propTarget);
            if (prop == P::Opacity || prop == P::PaintOpacity || prop == P::EffectOpacity ||
                prop == P::TrimStart || prop == P::TrimEnd || prop == P::StopOffset || prop == P::ConstraintStrength)
                value = std::clamp(value, 0.0f, 1.0f);
            if (prop == P::StrokeWidth) value = std::clamp(value, 0.0f, 1024.0f);
            if (prop == P::Width || prop == P::Height || prop == P::BoneLength || prop == P::CornerRadius || prop == P::EffectRadius)
                value = std::max(0.0f, value);
            std::int64_t target = ref;
            for (std::size_t i = 0; i < keys.size(); ++i) {
                if (std::abs(keys[i].timeSec - time) > eps) continue;
                if (target >= 0 && target != static_cast<std::int64_t>(i)) return false; // Don't overwrite another key on drag.
                target = static_cast<std::int64_t>(i);
                break;
            }
            motion_editor_keyframe_t key{};
            if (target >= 0 &&
                MotionEditor_GetKeyframeInfo(motionEditor_.SessionHandle(), keys[target].globalIndex, &key) != MOTION_EDITOR_OK)
                return false;
            key.time_sec = time;
            key.scalar_value = value;
            const auto interp = payload.GetExtraString("interp");
            if (interp == "Linear") key.interp_kind = 0u;
            else if (interp == "Step") key.interp_kind = 1u;
            else if (!interp.empty()) {
                key.interp_kind = 2u;
                if (interp == "Bezier") {
                    key.p0 = static_cast<float>(payload.GetExtraDouble("outTx", 0.33));
                    key.p1 = static_cast<float>(payload.GetExtraDouble("outTy", 0.33));
                    key.p2 = static_cast<float>(payload.GetExtraDouble("inTx", 0.67));
                    key.p3 = static_cast<float>(payload.GetExtraDouble("inTy", 0.67));
                    if (!std::isfinite(key.p0) || !std::isfinite(key.p1) || !std::isfinite(key.p2) || !std::isfinite(key.p3)) return false;
                    key.p0 = std::clamp(key.p0, 0.0f, 1.0f); key.p1 = std::clamp(key.p1, -2.0f, 3.0f);
                    key.p2 = std::clamp(key.p2, 0.0f, 1.0f); key.p3 = std::clamp(key.p3, -2.0f, 3.0f);
                } else if (interp == "EaseIn") {
                    key.p0=0.42f; key.p1=0.0f; key.p2=1.0f; key.p3=1.0f;
                } else if (interp == "EaseOut") {
                    key.p0=0.0f; key.p1=0.0f; key.p2=0.58f; key.p3=1.0f;
                } else if (interp == "EaseInOut") {
                    key.p0=0.42f; key.p1=0.0f; key.p2=0.58f; key.p3=1.0f;
                } else return false;
            }
            const bool ok = target >= 0
                ? motionEditor_.PatchKeyframe(keys[target].globalIndex, key)
                : motionEditor_.AddKeyframe(track.globalIndex, key, nullptr);
            if (!ok) return false;
            selectedSequencerKeys_.clear();
            const auto updated = motionEditor_.GetTrackKeyframes(track.globalIndex);
            for (std::size_t ki = 0; ki < updated.size(); ++ki) {
                if (std::abs(updated[ki].timeSec - time) <= eps) {
                    selectedSequencerKeys_.push_back(KeyframeRef{ti, ki});
                    break;
                }
            }
        }
        (void)motionEditor_.SelectLocalTrack(static_cast<std::uint32_t>(ti));
        transactionBus_.BreakCoalesceChain();
        motionScrubForceSeek_ = true;
        (void)motionEditor_.ScrubActiveClip(motionEditor_.CurrentTime());
        SyncMotionToUi();
        SyncDocumentTabsToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("motion_patch_keyframe", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t kfIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("keyframeGlobalIndex", 0)));
        motion_editor_keyframe_t kf{};
        if (MotionEditor_GetKeyframeInfo(motionEditor_.SessionHandle(), kfIdx, &kf) != MOTION_EDITOR_OK) {
            return false;
        }
        if (payload.extras.count("timeSec")) {
            kf.time_sec = static_cast<float>(payload.GetExtraDouble("timeSec", kf.time_sec));
        }
        if (payload.extras.count("value") || payload.floatVal != 0.0f) {
            kf.scalar_value = static_cast<float>(payload.GetExtraDouble("value", payload.floatVal));
        }
        if (payload.extras.count("interpKind")) {
            kf.interp_kind = static_cast<std::uint8_t>(payload.GetExtraInt("interpKind", kf.interp_kind));
        }
        if (payload.extras.count("p0")) kf.p0 = static_cast<float>(payload.GetExtraDouble("p0", kf.p0));
        if (payload.extras.count("p1")) kf.p1 = static_cast<float>(payload.GetExtraDouble("p1", kf.p1));
        if (payload.extras.count("p2")) kf.p2 = static_cast<float>(payload.GetExtraDouble("p2", kf.p2));
        if (payload.extras.count("p3")) kf.p3 = static_cast<float>(payload.GetExtraDouble("p3", kf.p3));
        const bool ok = motionEditor_.PatchKeyframe(kfIdx, kf, payload.GetExtraString("mergeKey"));
        if (ok) {
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_set_keyframe_easing", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t kfIdx = MOTION_EDITOR_INVALID_INDEX;
        if (payload.extras.count("keyframeGlobalIndex")) {
            kfIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("keyframeGlobalIndex", 0)));
        } else {
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            if (tracks.empty()) return false;
            const std::uint32_t trLocal = static_cast<std::uint32_t>(
                std::clamp<std::int64_t>(
                    payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(motionEditor_.ActiveLocalTrackIndex())),
                    0,
                    static_cast<std::int64_t>(tracks.size() - 1u)));
            const auto keys = motionEditor_.GetTrackKeyframes(tracks[trLocal].globalIndex);
            if (keys.empty()) return false;
            const std::size_t keyLocal = static_cast<std::size_t>(
                std::clamp<std::int64_t>(payload.GetExtraInt("keyIdx", 0), 0, static_cast<std::int64_t>(keys.size() - 1u)));
            kfIdx = keys[keyLocal].globalIndex;
        }
        motion_editor_keyframe_t kf{};
        if (MotionEditor_GetKeyframeInfo(motionEditor_.SessionHandle(), kfIdx, &kf) != MOTION_EDITOR_OK) {
            return false;
        }
        const double rawP0 = payload.GetExtraDouble("p0", kf.p0);
        const double rawP1 = payload.GetExtraDouble("p1", kf.p1);
        const double rawP2 = payload.GetExtraDouble("p2", kf.p2);
        const double rawP3 = payload.GetExtraDouble("p3", kf.p3);
        if (!std::isfinite(rawP0) || !std::isfinite(rawP1) || !std::isfinite(rawP2) || !std::isfinite(rawP3)) {
            return false;
        }
        kf.interp_kind = static_cast<std::uint8_t>(std::clamp<std::int64_t>(
            payload.GetExtraInt("interpKind", kf.interp_kind), 0, 4));
        kf.p0 = std::clamp(static_cast<float>(rawP0), 0.0f, 1.0f);
        kf.p1 = std::clamp(static_cast<float>(rawP1), -2.0f, 3.0f);
        kf.p2 = std::clamp(static_cast<float>(rawP2), 0.0f, 1.0f);
        kf.p3 = std::clamp(static_cast<float>(rawP3), -2.0f, 3.0f);
        const bool ok = motionEditor_.PatchKeyframe(kfIdx, kf, payload.GetExtraString("mergeKey", "Motion.Easing"));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_patch_track_spring", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t trGlobal = MOTION_EDITOR_INVALID_INDEX;
        if (payload.extras.count("trackGlobalIndex")) {
            trGlobal = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("trackGlobalIndex", 0)));
        } else {
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            if (tracks.empty()) return false;
            const std::uint32_t trLocal = static_cast<std::uint32_t>(
                std::clamp<std::int64_t>(
                    payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(motionEditor_.ActiveLocalTrackIndex())),
                    0,
                    static_cast<std::int64_t>(tracks.size() - 1u)));
            trGlobal = tracks[trLocal].globalIndex;
        }
        motion_editor_track_info_t tinfo{};
        if (MotionEditor_GetTrackInfo(motionEditor_.SessionHandle(), trGlobal, &tinfo) != MOTION_EDITOR_OK) {
            return false;
        }
        const float stiffness = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("stiffness", tinfo.spring_stiffness)));
        const float damping = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("damping", tinfo.spring_damping)));
        const float mass = std::max(0.05f, static_cast<float>(payload.GetExtraDouble("mass", tinfo.spring_mass > 0.01f ? tinfo.spring_mass : 1.0f)));
        const bool ok = motionEditor_.PatchTrackSpring(trGlobal, stiffness, damping, mass, payload.GetExtraString("mergeKey"));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_event", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t clipIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(motionEditor_.ActiveClipIndex()))));
        motion_editor_event_key_t ev{};
        ev.time_sec = payload.extras.count("timeSec")
            ? static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime()))
            : (payload.sequencerTime > 0.0f ? payload.sequencerTime : motionEditor_.CurrentTime());
        ev.event_id = static_cast<std::int32_t>(payload.GetExtraInt("eventId", 1));
        ev.int_arg = static_cast<std::int32_t>(payload.GetExtraInt("intArg", 0));
        ev.float_arg = static_cast<float>(payload.GetExtraDouble("floatArg", 0.0));
        const std::string evName = !payload.textPayload.empty() ? payload.textPayload : "OnMotionEvent";
        std::snprintf(ev.name, sizeof(ev.name), "%s", evName.c_str());
        const std::string evArg = payload.GetExtraString("stringArg");
        std::snprintf(ev.string_arg, sizeof(ev.string_arg), "%s", evArg.c_str());
        const bool ok = motionEditor_.AddEventKey(clipIdx, ev, nullptr);
        if (ok) {
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_remove_event", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t clipIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(motionEditor_.ActiveClipIndex()))));
        const std::uint32_t evIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("eventIndex", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        const bool ok = motionEditor_.RemoveEventKey(clipIdx, evIdx);
        if (ok) {
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_collider", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        if (motionEditor_.IsAnim2d()) {
            aero_engine::anim2d::Anim2DMountDef m{};
            m.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Hurtbox");
            m.kind = static_cast<aero_engine::anim2d::Anim2DMountKind>(std::clamp<std::int64_t>(payload.GetExtraInt("role", 1), 0, 3));
            m.shape = aero_engine::anim2d::Anim2DColliderShape::Aabb;
            m.halfW = static_cast<float>(payload.GetExtraDouble("halfW", 0.45));
            m.halfH = static_cast<float>(payload.GetExtraDouble("halfH", 0.55));
            std::uint32_t idx = 0u;
            const bool ok = motionEditor_.AddMountAnim2D(motionEditor_.ActiveClipIndex(), m, &idx);
            if (ok) {
                anim2dSelectedFocusKind_ = "mount";
                anim2dSelectedMountIdx_ = static_cast<std::int32_t>(idx);
                SyncMotionToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
            return ok;
        }
        motion_editor_collider_t col{};
        col.bone_node_index = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("boneNodeIndex", 0)));
        col.shape = static_cast<std::uint8_t>(payload.GetExtraInt("shape", 1)); // OBB default
        col.role = static_cast<std::uint8_t>(payload.GetExtraInt("role", 0));   // Hitbox default
        col.layer_mask = static_cast<std::uint16_t>(payload.GetExtraInt("layerMask", 1));
        col.offset_x = static_cast<float>(payload.GetExtraDouble("offsetX", 0.0));
        col.offset_y = static_cast<float>(payload.GetExtraDouble("offsetY", 0.0));
        col.half_w = static_cast<float>(payload.GetExtraDouble("halfW", 24.0));
        col.half_h = static_cast<float>(payload.GetExtraDouble("halfH", 16.0));
        col.rotation_rad = static_cast<float>(payload.GetExtraDouble("rotationRad", 0.0));
        const std::string colName = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Hitbox");
        std::snprintf(col.name, sizeof(col.name), "%s", colName.c_str());
        std::uint32_t outColIdx = 0u;
        const bool ok = motionEditor_.AddCollider(col, &outColIdx);
        if (ok) {
            if (motionEditor_.IsAnim2d()) {
                anim2dSelectedFocusKind_ = "mount";
                anim2dSelectedMountIdx_ = static_cast<std::int32_t>(outColIdx);
            }
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
#include "MotionPaintStackCommands.inl"

    auto motionExportVector=[this](const EditorCommandPayload& p,bool lottie) {
        using namespace aero::motion;
        if (!motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        std::vector<std::uint8_t> bytes;
        MotionDocumentOwner doc;
        std::string error;
        if (!motionEditor_.ExportAmobBytes(bytes,&error) ||
            !DecodeAmobOwned(bytes.data(),bytes.size(),doc,&error)) {
            AppendConsoleLog(ConsoleSeverity::Error,"MotionExport",error.empty()?"Could not read the active document.":error);
            return false;
        }
        const auto ab=static_cast<std::uint32_t>(p.GetExtraInt("artboardIndex",motionEditor_.ActiveArtboardIndex()));
        const auto defaultClip=ab<doc.View().artboards.size() &&
            ab==motionEditor_.ActiveArtboardIndex() && doc.View().artboards[ab].clipsRange.count>0u ?
            motionEditor_.ActiveClipIndex() : kMotionInvalidIndex;
        const auto clip=static_cast<std::uint32_t>(p.GetExtraInt("clipIndex",defaultClip));
        MotionVectorExportOptions options;
        const auto exportResources=appHost_.ResourceStore();
        if (exportResources) options.fontAtlas=&exportResources->Fonts();
        std::size_t remainingBitmapBytes=8u*1024u*1024u;
        options.loadBitmap=[&](std::string_view uri) {
            return LoadMotionBitmapForExport(assetDb_.ProjectRoot(),uri,remainingBitmapBytes);
        };
        const auto result=lottie?ExportMotionLottie(doc.View(),ab,clip,options):ExportMotionSvg(doc.View(),ab,clip,options);
        if (!result.ok) {
            AppendConsoleLog(ConsoleSeverity::Error,"MotionExport",result.error);
            return false;
        }
        const auto ext=lottie?".json":".svg";
        auto target=p.assetPath.empty()?activeMotionPath_:U8Path(p.assetPath);
        if (target.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn,"MotionExport","Save the .amob or specify a destination first.");
            return false;
        }
        if (!target.is_absolute()&&!assetDb_.ProjectRoot().empty()) target=assetDb_.ProjectRoot()/target;
        std::error_code ec;
        if (p.assetPath.empty()) {
            target.replace_extension(ext);
            const auto original=target;
            for (int i=2;i<1000&&std::filesystem::exists(target,ec)&&!ec;++i) {
                target=original.parent_path()/(original.stem().native()+U8Path("-"+std::to_string(i)).native()+original.extension().native());
            }
        } else if (target.extension().empty()) {
            target.replace_extension(ext);
        }
        const bool exists=std::filesystem::exists(target,ec);
        if (ec||target.extension()!=ext||(exists&&!p.GetExtraBool("overwrite",false))) {
            AppendConsoleLog(ConsoleSeverity::Error,"MotionExport","Destination exists, is inaccessible, or has the wrong extension.");
            return false;
        }
        if (!WriteFileUtf8(target,result.text)) {
            AppendConsoleLog(ConsoleSeverity::Error,"MotionExport","Could not write "+ToUtf8GenericStr(target));
            return false;
        }
        for (const auto& warning:result.warnings) AppendConsoleLog(ConsoleSeverity::Warn,"MotionExport",warning);
        AppendConsoleLog(ConsoleSeverity::Info,"MotionExport","Exported "+ToUtf8GenericStr(target));
        return true;
    };
    reg("motion_export_svg",[motionExportVector](const EditorCommandPayload& p) {return motionExportVector(p,false);});
    reg("motion_export_lottie",[motionExportVector](const EditorCommandPayload& p) {return motionExportVector(p,true);});
#include "MotionBundlePublishCommand.inl"
    reg("motion_export_interactive_copy", [this](const EditorCommandPayload& payload) {
        namespace fs = std::filesystem;
        using namespace aero::motion;
        if (!motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        const auto fail = [this](std::string message) {
            AppendConsoleLog(ConsoleSeverity::Error, "MotionExport", std::move(message));
            return false;
        };
        std::vector<std::uint8_t> bytes;
        MotionDocumentOwner native;
        std::string error;
        if (!motionEditor_.ExportAmobBytes(bytes, &error) ||
            !DecodeAmobOwned(bytes.data(), bytes.size(), native, &error)) {
            return fail(error.empty() ? "Could not validate the interactive document." : error);
        }
        fs::path target = payload.assetPath.empty() ? activeMotionPath_ : U8Path(payload.assetPath);
        if (target.empty()) return fail("Save the active motion or specify an export destination.");
        if (!target.is_absolute() && !assetDb_.ProjectRoot().empty()) target = assetDb_.ProjectRoot() / target;
        if (payload.assetPath.empty()) {
            target.replace_extension(".interactive.amob");
            const auto first = target;
            std::error_code ec;
            for (unsigned serial = 2; fs::exists(target, ec) && !ec; ++serial) {
                if (serial == 1000) return fail("Choose a different interactive export destination.");
                target = first.parent_path() / (first.stem().native() +
                    U8Path("-" + std::to_string(serial)).native() + first.extension().native());
            }
            if (ec) return fail("Could not inspect the interactive export directory.");
        } else if (target.extension().empty()) {
            target.replace_extension(".amob");
        }
        if (target.extension() != ".amob") return fail("The interactive export destination needs an .amob extension.");
        if (target.parent_path().empty()) target = fs::path(".") / target;

        // Reserve a private staging directory beside the output. The final
        // copy uses no-overwrite semantics even if the filename is raced.
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        std::error_code ec;
        fs::path staging;
        for (unsigned serial = 0; serial < 32; ++serial) {
            const auto candidate = target.parent_path() /
                U8Path(".aerostudio-motion-export-" + std::to_string(stamp) + "-" + std::to_string(serial));
            if (fs::create_directory(candidate, ec)) { staging = candidate; break; }
            if (ec) break;
        }
        if (staging.empty()) return fail("Could not stage the interactive export beside its destination.");
        const auto staged = staging / "motion.amob";
        const auto clearStage = [&]() {
            std::error_code ignored;
            (void)fs::remove(staged, ignored);
            (void)fs::remove(staging, ignored);
        };
        if (!WriteFileUtf8(staged, std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()))) {
            clearStage();
            return fail("Could not write the staged interactive export.");
        }
        fs::create_hard_link(staged, target, ec);
        if (ec) { // FAT/removable volumes may not support hard links.
            ec.clear();
            if (!fs::copy_file(staged, target, fs::copy_options::none, ec)) {
                clearStage();
                return fail("The interactive destination exists or could not be written.");
            }
        }
        clearStage();
        const auto& document = native.View();
        if (std::any_of(document.meshes.begin(), document.meshes.end(), [&](const auto& mesh) {
                return !document.ResolveString(mesh.imageAssetUri).empty();
            })) {
            AppendConsoleLog(ConsoleSeverity::Warn, "MotionExport",
                "The AMOB retains external image references. Ship those project images with the copy.");
        }
        AppendConsoleLog(ConsoleSeverity::Info, "MotionExport", "Exported interactive AMOB: " + ToUtf8GenericStr(target));
        return true;
    });
    reg("motion_export_amob", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::filesystem::path target = payload.assetPath.empty() ? activeMotionPath_ : U8Path(payload.assetPath);
        if (!target.empty() && !target.is_absolute() && !assetDb_.ProjectRoot().empty()) {
            target = assetDb_.ProjectRoot() / target;
        }
        std::string saveErr;
        const bool ok = motionEditor_.SaveAmobFile(target, &saveErr);
        if (ok) {
            activeMotionPath_ = motionEditor_.ActiveFilePath();
            AppendConsoleLog(ConsoleSeverity::Info, "Motion", "Exported .amob: " + ToUtf8GenericStr(activeMotionPath_.filename()));
        } else {
            AppendConsoleLog(ConsoleSeverity::Error, "Motion", saveErr.empty() ? "Failed to export .amob" : saveErr);
        }
        return ok;
    });
    reg("motion_select_node", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::int64_t rawNodeIdx = 0;
        if (payload.extras.count("nodeIndex")) {
            rawNodeIdx = payload.GetExtraInt("nodeIndex", 0);
        } else if ((payload.entityId & kMotionOutlinerIdMask) != 0u) {
            rawNodeIdx = static_cast<std::int64_t>(payload.entityId & ~kMotionOutlinerIdMask);
        } else {
            rawNodeIdx = static_cast<std::int64_t>(std::lround(payload.floatVal));
        }

        if (motionEditor_.IsAnim2d()) {
            inspectorShowingMotionState_ = false;
            if (rawNodeIdx == -2000) {
                anim2dSelectedFocusKind_ = "material";
                (void)motionEditor_.SelectNode(0u);
            } else if (rawNodeIdx == -2001) {
                anim2dSelectedFocusKind_ = "controller";
                (void)motionEditor_.SelectNode(0u);
                if (const auto* a2 = motionEditor_.GetAnim2DAsset(); a2 && !a2->controllerScript.empty()) {
                    EditorCommandPayload openPl;
                    openPl.assetPath = a2->controllerScript;
                    if (!ExecuteCommand("open_asset", openPl) && !assetDb_.ProjectRoot().empty()) {
                        std::filesystem::path p = U8Path(a2->controllerScript);
                        if (!p.is_absolute()) p = (assetDb_.ProjectRoot() / p).lexically_normal();
                        std::error_code ec;
                        if (std::filesystem::is_regular_file(p, ec)) {
                            activeEditorMode_ = EditorContextMode::Script;
                            OpenScriptInTab(p, true);
                        }
                    }
                }
            } else if (rawNodeIdx >= 10000) {
                const auto ci = static_cast<std::uint32_t>(rawNodeIdx - 10000);
                if (ci != motionEditor_.ActiveClipIndex()) (void)motionEditor_.SelectClip(ci);
                anim2dSelectedFocusKind_ = "clip";
                (void)motionEditor_.SelectNode(0u);
            } else {
                anim2dSelectedFocusKind_ = "actor";
                (void)motionEditor_.SelectNode(0u);
            }
            SyncMotionToUi();
            (void)RenderMotionViewportAndPublishTexture();
            SyncStatusBarToUi();
            return true;
        }

        std::uint32_t nodeIdx = 0u;
        if (rawNodeIdx <= -1000) {
            const std::uint32_t colIdx = static_cast<std::uint32_t>(-1000 - rawNodeIdx);
            const auto cols = motionEditor_.GetColliders();
            if (colIdx < cols.size()) {
                nodeIdx = cols[colIdx].boneNodeIndex;
            }
        } else {
            nodeIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, rawNodeIdx));
        }
        const bool alreadySelected =
            (motionEditor_.SelectedNodeIndex() == nodeIdx) &&
            !inspectorShowingMotionState_ &&
            !inspectorShowingAsset_;
        const bool ok = motionEditor_.SelectNode(nodeIdx);
        if (ok && !alreadySelected) {
            inspectorShowingMotionState_ = false;
            SyncMotionHierarchyToUi();
            SyncInspectorToUi();
            (void)RenderMotionViewportAndPublishTexture();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_patch_node", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t nodeIdx = payload.extras.count("nodeIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("nodeIndex", 0)))
            : motionEditor_.SelectedNodeIndex();
        const auto nodes = motionEditor_.GetNodes();
        if (nodeIdx >= nodes.size()) return false;
        const auto& nd = nodes[nodeIdx];
        constexpr float kDegToRad = 3.14159265f / 180.0f;
        const float x = static_cast<float>(payload.GetExtraDouble("x", nd.x));
        const float y = static_cast<float>(payload.GetExtraDouble("y", nd.y));
        const float rot = payload.extras.count("rotationDeg")
            ? static_cast<float>(payload.GetExtraDouble("rotationDeg", 0.0)) * kDegToRad
            : static_cast<float>(payload.GetExtraDouble("rotationRad", nd.rotationRad));
        const float sx = static_cast<float>(payload.GetExtraDouble("scaleX", nd.scaleX));
        const float sy = static_cast<float>(payload.GetExtraDouble("scaleY", nd.scaleY));
        const float op = std::clamp(static_cast<float>(payload.GetExtraDouble("opacity", nd.opacity)), 0.0f, 1.0f);
        const bool hidden = payload.GetExtraBool("hidden", nd.hidden);
        const bool ok = motionEditor_.PatchNodeRestTransform(
            nodeIdx, x, y, rot, sx, sy, op, hidden, payload.GetExtraString("mergeKey"));
        if (ok) {
            if (motionEditor_.IsAutoKeyEnabled()) {
                (void)motionEditor_.AutoKeyNodeTransform(nodeIdx, motionEditor_.CurrentTime());
                SyncMotionTimelineToUi();
            }
            SyncMotionHierarchyToUi();
            SyncInspectorToUi();
            (void)RenderMotionViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_toggle_node_hidden", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::int64_t rawNode = payload.extras.count("nodeIndex")
            ? payload.GetExtraInt("nodeIndex", -1)
            : static_cast<std::int64_t>(motionEditor_.SelectedNodeIndex());
        if (motionEditor_.IsAnim2d()) return false;
        const std::uint32_t nodeIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, rawNode));
        const auto nodes = motionEditor_.GetNodes();
        if (nodeIdx >= nodes.size()) return false;
        const auto& nd = nodes[nodeIdx];
        const bool ok = motionEditor_.PatchNodeRestTransform(
            nodeIdx, nd.x, nd.y, nd.rotationRad, nd.scaleX, nd.scaleY, nd.opacity, !nd.hidden);
        if (ok) {
            SyncMotionHierarchyToUi();
            SyncInspectorToUi();
            (void)RenderMotionViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
#include "MotionImageMeshCommands.inl"
#include "MotionTextCommands.inl"
    reg("motion_add_node", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint8_t kind = static_cast<std::uint8_t>(
            std::clamp<std::int64_t>(payload.GetExtraInt("kind", 1), 0, 8));
        const std::string name = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name", kind == 1u ? "Bone" : (kind == 2u ? "Shape" : "Group"));
        std::uint32_t parentIdx = 0u;
        if (payload.extras.count("parentNodeIndex")) {
            parentIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("parentNodeIndex", 0)));
        } else if (motionEditor_.SelectedNodeIndex() != MOTION_EDITOR_INVALID_INDEX) {
            parentIdx = motionEditor_.SelectedNodeIndex();
        }
        const float x = static_cast<float>(payload.GetExtraDouble("x", 0.0));
        const float y = static_cast<float>(payload.GetExtraDouble("y", 0.0));
        const float boneLen = static_cast<float>(payload.GetExtraDouble("boneLength", 36.0));
        const bool ok = motionEditor_.AddNode(parentIdx, kind, name, x, y, boneLen, nullptr);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_ik", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        bool ok = false;
        if (payload.extras.count("upperNodeIndex") &&
            payload.extras.count("lowerNodeIndex") &&
            payload.extras.count("targetNodeIndex")) {
            const std::uint32_t upper = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("upperNodeIndex", 0)));
            const std::uint32_t lower = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("lowerNodeIndex", 0)));
            const std::uint32_t target = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("targetNodeIndex", 0)));
            const float strength = static_cast<float>(payload.GetExtraDouble("strength", 1.0));
            ok = motionEditor_.AddIkConstraint(upper, lower, target, strength, nullptr);
        } else {
            const std::uint32_t baseNode = payload.extras.count("nodeIndex")
                ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("nodeIndex", 0)))
                : motionEditor_.SelectedNodeIndex();
            ok = motionEditor_.CreateAndBindIkRig(baseNode, nullptr);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    const auto setVectorBoneBinding = [this](const EditorCommandPayload& payload, bool bind) {
        if (motionStageMode_ != MotionStageMode::Design || !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        const auto node = payload.GetExtraInt("nodeIndex", motionEditor_.SelectedNodeIndex());
        if (node < 0 || node >= MOTION_EDITOR_INVALID_INDEX ||
            motionLockedNodes_.count(static_cast<std::uint32_t>(node)) != 0u) return false;
        std::string error;
        if (!motionEditor_.SetVectorBoneBinding(static_cast<std::uint32_t>(node), bind, &error)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Motion Rig", error.empty() ? "Bone binding could not be changed." : error);
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        SyncDocumentTabsToUi();
        SyncStatusBarToUi();
        (void)RenderMotionViewportAndPublishTexture();
        AppendConsoleLog(ConsoleSeverity::Info, "Motion Rig", bind
            ? "Vector bound to bones. Animate the bones to deform the path."
            : "Vector bone binding removed.");
        return true;
    };
    reg("motion_vector_auto_bind", [setVectorBoneBinding](const EditorCommandPayload& p) { return setVectorBoneBinding(p, true); });
    reg("motion_vector_unbind", [setVectorBoneBinding](const EditorCommandPayload& p) { return setVectorBoneBinding(p, false); });

    reg("motion_delete_node", [this, pruneSelectedSequencerKeys](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::int64_t rawIdx = payload.extras.count("nodeIndex")
            ? payload.GetExtraInt("nodeIndex", -1)
            : (motionEditor_.SelectedNodeIndex() != MOTION_EDITOR_INVALID_INDEX
                ? static_cast<std::int64_t>(motionEditor_.SelectedNodeIndex())
                : -1);
        bool ok = false;
        if (motionEditor_.IsAnim2d()) {
            ok = false;
        } else if (rawIdx <= -1000) {
            const std::uint32_t colIdx = static_cast<std::uint32_t>(-1000 - rawIdx);
            ok = motionEditor_.RemoveCollider(colIdx);
        } else if (rawIdx >= 0) {
            ok = motionEditor_.RemoveNode(static_cast<std::uint32_t>(rawIdx));
            if (!ok) {
                const auto* why = MotionEditor_GetLastError();
                if (why && why[0] != '\0') AppendConsoleLog(ConsoleSeverity::Warn, "Motion Rig", why);
            }
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            inspectorShowingMotionState_ = false;
            anim2dSelectedFocusKind_.clear();
            pruneSelectedSequencerKeys();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_pick_mask_source", [this](const EditorCommandPayload& payload) {
        const auto index = payload.GetExtraInt("nodeIndex", -1);
        if (index < 0 || !motionEditor_.CanUseAsVectorMask(static_cast<std::uint32_t>(index))) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Motion", "Choose a shape with a closed path as the mask source.");
            return false;
        }
        motionMaskSourceIndex_ = static_cast<std::uint32_t>(index);
        motionMaskSourceDocument_ = activeMotionPath_;
        motionMaskSourceRevision_ = transactionBus_.Revision();
        AppendConsoleLog(ConsoleSeverity::Info, "Motion", "Mask source picked. Right-click the target shape and apply it.");
        return true;
    });
    reg("motion_apply_vector_mask", [this](const EditorCommandPayload& payload) {
        const auto index = payload.GetExtraInt("nodeIndex", -1);
        if (index < 0 || IsMotionNodeLocked(static_cast<std::uint32_t>(index)) ||
            motionMaskSourceIndex_ == MOTION_EDITOR_INVALID_INDEX ||
            motionMaskSourceDocument_ != activeMotionPath_ ||
            motionMaskSourceRevision_ != transactionBus_.Revision() ||
            !motionEditor_.SetVectorMask(static_cast<std::uint32_t>(index), motionMaskSourceIndex_)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Motion", "Pick a different closed mask source in the current artboard, then apply it to an unlocked shape.");
            return false;
        }
        motionMaskSourceIndex_ = MOTION_EDITOR_INVALID_INDEX;
        SyncMotionToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_clear_vector_mask", [this](const EditorCommandPayload& payload) {
        const auto index = payload.GetExtraInt("nodeIndex", -1);
        if (index < 0 || IsMotionNodeLocked(static_cast<std::uint32_t>(index)) ||
            !motionEditor_.SetVectorMask(static_cast<std::uint32_t>(index), MOTION_EDITOR_INVALID_INDEX)) return false;
        SyncMotionToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });

    reg("motion_rename_node", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::int64_t rawIdx = payload.extras.count("nodeIndex")
            ? payload.GetExtraInt("nodeIndex", -1)
            : (motionEditor_.SelectedNodeIndex() != MOTION_EDITOR_INVALID_INDEX
                ? static_cast<std::int64_t>(motionEditor_.SelectedNodeIndex())
                : -1);
        const std::string nextName = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name");
        if (nextName.empty()) return false;
        bool ok = false;
        if (rawIdx <= -1000) {
            const std::uint32_t colIdx = static_cast<std::uint32_t>(-1000 - rawIdx);
            motion_editor_collider_t col{};
            bool gotCol = false;
            if (motionEditor_.IsAnim2d()) {
                const auto cols = motionEditor_.GetColliders();
                if (colIdx < cols.size()) {
                    const auto& c = cols[colIdx];
                    col.index = c.index;
                    col.bone_node_index = c.boneNodeIndex;
                    col.shape = c.shape;
                    col.role = c.role;
                    col.layer_mask = c.layerMask;
                    col.offset_x = c.offsetX;
                    col.offset_y = c.offsetY;
                    col.half_w = c.halfW;
                    col.half_h = c.halfH;
                    col.rotation_rad = c.rotationRad;
                    gotCol = true;
                }
            } else {
                gotCol = (MotionEditor_GetColliderInfo(motionEditor_.SessionHandle(), colIdx, &col) == MOTION_EDITOR_OK);
            }
            if (gotCol) {
                std::snprintf(col.name, sizeof(col.name), "%s", nextName.c_str());
                ok = motionEditor_.PatchCollider(colIdx, col);
            }
        } else if (rawIdx >= 0) {
            ok = motionEditor_.RenameNode(static_cast<std::uint32_t>(rawIdx), nextName);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionHierarchyToUi();
            SyncInspectorToUi();
            SyncMotionTimelineToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_reparent_bone", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::int64_t childIdx = payload.extras.count("nodeIndex")
            ? payload.GetExtraInt("nodeIndex", -1)
            : static_cast<std::int64_t>(payload.entityId);
        const std::int64_t parentIdx = payload.extras.count("parentNodeIndex")
            ? payload.GetExtraInt("parentNodeIndex", -1)
            : static_cast<std::int64_t>(payload.parentEntityId);
        if (childIdx <= 0 || parentIdx < 0 || childIdx == parentIdx) return false;
        const bool ok = motionEditor_.ReparentNode(
            static_cast<std::uint32_t>(childIdx),
            static_cast<std::uint32_t>(parentIdx));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionHierarchyToUi();
            SyncInspectorToUi();
            (void)RenderMotionViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    auto handleToggleSplitRs = [this](const EditorCommandPayload& payload) -> bool {
        if (activeEditorMode_ == EditorContextMode::AssetPreview) {
            return false;
        }
        std::filesystem::path restoredFromScriptPath;
        if (activeEditorMode_ == EditorContextMode::Script) {
            OpenDocumentTab visualTab{};
            bool foundVisual = false;
            auto trySelectRel = [&](std::string_view rel) {
                if (rel.empty() || foundVisual) return;
                for (const auto& t : openDocumentTabs_) {
                    if (t.relPath == rel && t.assetKind != DocumentAssetKind::Script &&
                        t.assetKind != DocumentAssetKind::AssetPreview) {
                        visualTab = t;
                        foundVisual = true;
                        break;
                    }
                }
            };
            auto trySelectAbs = [&](const std::filesystem::path& absP, DocumentAssetKind kind) {
                if (absP.empty() || foundVisual) return;
                std::error_code eqEc;
                for (const auto& t : openDocumentTabs_) {
                    if (t.assetKind == kind &&
                        (t.absPath == absP || (!t.absPath.empty() && std::filesystem::equivalent(t.absPath, absP, eqEc)))) {
                        visualTab = t;
                        foundVisual = true;
                        return;
                    }
                }
                visualTab.relPath = RelativeProjectPath(absP);
                visualTab.absPath = absP;
                visualTab.assetKind = kind;
                visualTab.displayName = ToUtf8GenericStr(absP.filename());
                foundVisual = true;
            };
            trySelectRel(lastVisualDocumentRelPath_);
            trySelectAbs(activeXamlPath_, DocumentAssetKind::Xaml);
            trySelectAbs(activeMotionPath_, DocumentAssetKind::Motion);
            trySelectAbs(activeSequencerPath_, DocumentAssetKind::Sequencer);
            trySelectAbs(activeGraphPath_, DocumentAssetKind::Graph);
            trySelectAbs(activeScenePath_, DocumentAssetKind::Scene);
            if (!foundVisual) {
                for (auto it = openDocumentTabs_.rbegin(); it != openDocumentTabs_.rend(); ++it) {
                    if (it->assetKind != DocumentAssetKind::Script &&
                        it->assetKind != DocumentAssetKind::AssetPreview) {
                        visualTab = *it;
                        foundVisual = true;
                        break;
                    }
                }
            }
            if (!foundVisual) {
                return false;
            }
            restoredFromScriptPath = activeScriptPath_;
            if (!RestoreDocumentFromTab(visualTab, true)) {
                return false;
            }
        }
        const std::string requestedPath = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (companionSplitActive_ && requestedPath.empty() && !payload.GetExtraBool("forceOpen", false)) {
            companionSplitActive_ = false;
            companionScriptPath_.clear();
            SyncCompanionScriptSplitToUi(false, {});
            return true;
        }

        std::string suggestedRel;
        std::filesystem::path targetRs;
        if (!requestedPath.empty()) {
            if (const AssetRecord* rec = assetDb_.FindByRelativePath(requestedPath)) {
                targetRs = rec->absolutePath;
            } else if (!assetDb_.ProjectRoot().empty()) {
                std::error_code ec;
                const auto cand = assetDb_.ProjectRoot() / U8Path(requestedPath);
                if (std::filesystem::exists(cand, ec)) targetRs = cand;
            }
        } else {
            targetRs = ResolveCompanionScriptForActiveDocument(&suggestedRel);
            if (targetRs.empty() && !restoredFromScriptPath.empty()) {
                std::error_code ec;
                if (std::filesystem::exists(restoredFromScriptPath, ec)) {
                    targetRs = restoredFromScriptPath;
                }
            }
        }

        if (targetRs.empty() && payload.GetExtraBool("createIfMissing", false) && !assetDb_.ProjectRoot().empty()) {
            if (suggestedRel.empty()) suggestedRel = "scripts/CompanionScript.rs";
            realscript::text::AssetGuid guid{};
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            const bool created = assetDb_.CreateNewAsset(AssetKind::RealScript, suggestedRel, "component", &guid, nullptr);
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            if (created) {
                targetRs = assetDb_.ProjectRoot() / U8Path(suggestedRel);
                SyncAssetBrowserToUi();
            }
        }

        if (targetRs.empty()) {
            companionSplitActive_ = true;
            companionScriptPath_.clear();
            SyncCompanionScriptSplitToUi(true, suggestedRel);
            AppendConsoleLog(ConsoleSeverity::Info, "Script", "No companion .rs found; prompt shown to create or select");
            return true;
        }

        SnapshotCurrentDocumentBuffer();
        companionSplitActive_ = true;
        companionScriptPath_ = targetRs;
        activeScriptPath_ = targetRs;
        SyncCompanionScriptSplitToUi(false, {});
        SyncScriptTabsToUi();
        SyncCodeBreakpointsToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Script", "Opened companion split: " + ToUtf8GenericStr(targetRs.filename()));
        return true;
    };
    reg("toggle_split_rs", handleToggleSplitRs);
    reg("split_companion_script", handleToggleSplitRs);

    reg("save_companion_script", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        std::string code = payload.textPayload;
        if (code.empty() && rootObj.valid()) {
            aero::UnifiedValue bufVal{};
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                (void)ReadUnifiedValueString(appHost_, bufVal, code);
            }
        }
        return SaveCompanionScript(code);
    });
    reg("create_companion_script", [this](const EditorCommandPayload& payload) {
        if (assetDb_.ProjectRoot().empty()) return false;
        std::string rel = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (rel.empty()) {
            (void)ResolveCompanionScriptForActiveDocument(&rel);
        }
        if (rel.empty()) rel = "scripts/CompanionScript.rs";
        realscript::text::AssetGuid guid{};
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const bool created = assetDb_.CreateNewAsset(AssetKind::RealScript, rel, "component", &guid, nullptr);
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (!created) return false;
        SyncAssetBrowserToUi();
        companionSplitActive_ = true;
        companionScriptPath_ = assetDb_.ProjectRoot() / U8Path(rel);
        activeScriptPath_ = companionScriptPath_;
        SyncCompanionScriptSplitToUi(false, {});
        SyncScriptTabsToUi();
        SyncCodeBreakpointsToUi();
        return true;
    });
    reg("select_companion_script", [this](const EditorCommandPayload& payload) {
        const std::string target = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (target.empty()) return false;
        EditorCommandPayload pl{};
        pl.assetPath = target;
        pl.SetExtraBool("forceOpen", true);
        return ExecuteCommand("toggle_split_rs", pl);
    });
    reg("motion_import_vector_browse", [this](const EditorCommandPayload& p) {
        std::filesystem::path source = U8Path(p.GetExtraString("sourcePath", p.assetPath));
        if (source.empty()) {
            if (config_.headless) return false;
#ifdef _WIN32
            const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            IFileOpenDialog* dialog = nullptr;
            HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
            if (SUCCEEDED(hr) && dialog) {
                DWORD opts = 0;
                if (SUCCEEDED(dialog->GetOptions(&opts)))
                    (void)dialog->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST);
                const COMDLG_FILTERSPEC filters[] = {{L"Vector motion assets", L"*.svg;*.riv;*.amob"}};
                (void)dialog->SetFileTypes(1, filters);
                (void)dialog->SetTitle(L"Import Vector Animation Asset");
                hr = dialog->Show(static_cast<HWND>(cursorManager_.AttachedWindowHandle()));
                if (SUCCEEDED(hr)) {
                    IShellItem* item = nullptr;
                    if (SUCCEEDED(dialog->GetResult(&item)) && item) {
                        PWSTR path = nullptr;
                        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) source = std::filesystem::path(path);
                        CoTaskMemFree(path);
                        item->Release();
                    }
                }
                dialog->Release();
            }
            if (SUCCEEDED(init)) CoUninitialize();
            if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return true;
#endif
        }
        return !source.empty() && ImportExternalMotionFile(source, p.GetExtraString("targetFolder", "Motion"),
            p.GetExtraBool("openAfterImport", true), nullptr);
    });
    reg("motion_import_rive", [this](const EditorCommandPayload& payload) {
        const std::string srcStr = !payload.assetPath.empty()
            ? payload.assetPath
            : (!payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("sourcePath"));
        if (srcStr.empty()) return false;
        const std::string targetFolder = payload.GetExtraString("targetFolder", "Motion");
        const bool openAfter = payload.GetExtraBool("openAfterImport", true);
        return ImportExternalMotionFile(U8Path(srcStr), targetFolder, openAfter, nullptr);
    });
    reg("motion_cycle_clip", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        const auto clips = motionEditor_.GetClips();
        if (clips.empty()) return false;
        const std::uint32_t nextIdx = (motionEditor_.ActiveClipIndex() + 1u) % static_cast<std::uint32_t>(clips.size());
        motionScrubForceSeek_ = true;
        const bool ok = motionEditor_.SelectClip(nextIdx);
        if (ok) {
            selectedSequencerKeys_.clear();
            SyncMotionToUi();
            SyncMotionPlaybackTickToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_cycle_layer", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        const auto sum = motionEditor_.GetSummary();
        if (sum.layerCount == 0u) return false;
        const std::uint32_t nextLayer = (motionEditor_.ActiveLayerIndex() + 1u) % sum.layerCount;
        const bool ok = motionEditor_.SelectLayer(nextLayer);
        if (ok) {
            motionEditor_.ClearStateSelection();
            inspectorShowingMotionState_ = false;
            SyncMotionToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_transition", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t layerIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t fromIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("fromStateIndex", 0)));
        const std::uint32_t toIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("toStateIndex", 1)));
        const float dur = static_cast<float>(payload.GetExtraDouble("durationSec", 0.15));
        const bool ok = motionEditor_.AddStateTransition(layerIdx, fromIdx, toIdx, dur, nullptr);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionStateMachineToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_remove_transition", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t trIdx = static_cast<std::uint32_t>(
            std::max<std::int64_t>(0, payload.GetExtraInt("transitionGlobalIndex", 0)));
        const bool ok = motionEditor_.RemoveStateTransition(trIdx);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionStateMachineToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    auto parseMotionSmStateId = [](std::string_view id, std::uint32_t& outLayer, std::uint32_t& outState) -> bool {
        if (id.rfind("sm_l", 0u) != 0u) return false;
        const std::size_t sPos = id.find("_s", 4u);
        if (sPos == std::string_view::npos || sPos <= 4u || sPos + 2u >= id.size()) return false;
        const std::string lStr(id.substr(4u, sPos - 4u));
        const std::string sStr(id.substr(sPos + 2u));
        outLayer = static_cast<std::uint32_t>(std::strtoul(lStr.c_str(), nullptr, 10));
        outState = static_cast<std::uint32_t>(std::strtoul(sStr.c_str(), nullptr, 10));
        return true;
    };
    reg("motion_sm_select_state", [this, parseMotionSmStateId](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::string primary = !payload.graphNodeId.empty() ? payload.graphNodeId : payload.textPayload;
        if (primary.empty()) primary = payload.GetExtraString("stateId");
        std::uint32_t lIdx = motionEditor_.ActiveLayerIndex(), sIdx = MOTION_EDITOR_INVALID_INDEX;
        if (parseMotionSmStateId(primary, lIdx, sIdx)) {
            (void)motionEditor_.SelectLayer(lIdx);
            if (motionEditor_.SelectState(sIdx)) {
                motionScrubForceSeek_ = true;
                inspectorShowingMotionState_ = true;
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                selectedSequencerKeys_.clear();
                SyncMotionStateMachineToUi();
                SyncMotionTimelineToUi();
                SyncMotionPlaybackTickToUi();
                SyncInspectorToUi();
                (void)RenderMotionViewportAndPublishTexture();
                SyncStatusBarToUi();
                return true;
            }
        } else if (payload.extras.count("stateIndex")) {
            sIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("stateIndex", 0)));
            if (motionEditor_.SelectState(sIdx)) {
                motionScrubForceSeek_ = true;
                inspectorShowingMotionState_ = true;
                inspectorShowingAsset_ = false;
                inspectorShowingGraphNode_ = false;
                selectedSequencerKeys_.clear();
                SyncMotionStateMachineToUi();
                SyncMotionTimelineToUi();
                SyncMotionPlaybackTickToUi();
                SyncInspectorToUi();
                (void)RenderMotionViewportAndPublishTexture();
                SyncStatusBarToUi();
                return true;
            }
        }
        motionEditor_.ClearStateSelection();
        inspectorShowingMotionState_ = false;
        SyncMotionStateMachineToUi();
        SyncInspectorToUi();
        return true;
    });
    reg("motion_sm_move_state", [this, parseMotionSmStateId](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::string sid = !payload.graphNodeId.empty() ? payload.graphNodeId : payload.GetExtraString("stateId");
        std::uint32_t lIdx = 0u, sIdx = 0u;
        if (!parseMotionSmStateId(sid, lIdx, sIdx)) return false;
        const float nx = static_cast<float>(payload.GetExtraDouble("x", payload.pointerX));
        const float ny = static_cast<float>(payload.GetExtraDouble("y", payload.pointerY));
        motionEditor_.SetStateGraphNodePosition(lIdx, sIdx, nx, ny);
        SyncMotionStateMachineToUi();
        return true;
    });
    reg("motion_sm_connect", [this, parseMotionSmStateId](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t fL = 0u, fS = 0u, tL = 0u, tS = 0u;
        if (parseMotionSmStateId(payload.graphFromNode, fL, fS) &&
            parseMotionSmStateId(payload.graphToNode, tL, tS) &&
            fL == tL && fS != tS) {
            const float dur = static_cast<float>(payload.GetExtraDouble("durationSec", 0.15));
            const bool ok = motionEditor_.AddStateTransition(fL, fS, tS, dur, nullptr);
            if (ok) {
                transactionBus_.BreakCoalesceChain();
                SyncMotionStateMachineToUi();
                SyncInspectorToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
            return ok;
        }
        return false;
    });
    reg("motion_sm_add_and_connect", [this, parseMotionSmStateId](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t fL = 0u, fS = 0u;
        if (!parseMotionSmStateId(payload.graphFromNode, fL, fS)) return false;
        const float nx = static_cast<float>(payload.GetExtraDouble("x", payload.pointerX));
        const float ny = static_cast<float>(payload.GetExtraDouble("y", payload.pointerY));
        std::uint32_t newStateIdx = MOTION_EDITOR_INVALID_INDEX;
        const std::string stName = "State_" + std::to_string(fS + 1u) + "_Next";
        if (!motionEditor_.AddState(fL, stName, motionEditor_.ActiveClipIndex(), 3u, &newStateIdx) ||
            newStateIdx == MOTION_EDITOR_INVALID_INDEX) {
            return false;
        }
        motionEditor_.SetStateGraphNodePosition(fL, newStateIdx, nx, ny);
        (void)motionEditor_.AddStateTransition(fL, fS, newStateIdx, 0.15f, nullptr);
        (void)motionEditor_.SelectLayer(fL);
        (void)motionEditor_.SelectState(newStateIdx);
        inspectorShowingMotionState_ = true;
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        transactionBus_.BreakCoalesceChain();
        SyncMotionStateMachineToUi();
        SyncInspectorToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("motion_sm_disconnect", [this, parseMotionSmStateId](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t fL = 0u, fS = 0u, tL = 0u, tS = 0u;
        if (parseMotionSmStateId(payload.graphFromNode, fL, fS) &&
            parseMotionSmStateId(payload.graphToNode, tL, tS) &&
            fL == tL) {
            const auto trans = motionEditor_.GetLayerTransitions(fL);
            for (const auto& tr : trans) {
                if (tr.fromStateIndex == fS && tr.toStateIndex == tS) {
                    const bool ok = motionEditor_.RemoveStateTransition(tr.globalIndex);
                    if (ok) {
                        transactionBus_.BreakCoalesceChain();
                        SyncMotionStateMachineToUi();
                        SyncInspectorToUi();
                        SyncUndoHistoryToUi();
                        SyncStatusBarToUi();
                    }
                    return ok;
                }
            }
        }
        return false;
    });
    reg("motion_toggle_ik_mode", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        motionIkModeEnabled_ = !motionIkModeEnabled_;
        if (!motionIkModeEnabled_) {
            motionEditor_.ClearAllIkTargetOverrides();
        }
        SyncMotionToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("motion_set_ik_target", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t nodeIdx = payload.extras.count("nodeIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("nodeIndex", 0)))
            : motionEditor_.SelectedNodeIndex();
        const float x = static_cast<float>(payload.GetExtraDouble("x", payload.pointerX));
        const float y = static_cast<float>(payload.GetExtraDouble("y", payload.pointerY));
        const bool ok = motionEditor_.SetIkTargetOverride(nodeIdx, x, y);
        if (ok) {
            (void)RenderMotionViewportAndPublishTexture();
        }
        return ok;
    });
    reg("motion_clear_ik_overrides", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded()) return false;
        motionEditor_.ClearAllIkTargetOverrides();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("motion_create_new", [this](const EditorCommandPayload& payload) {
        const std::string folder = payload.GetExtraString("targetFolder", "Motion");
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name");
        const float w = static_cast<float>(payload.GetExtraDouble("width", 512.0));
        const float h = static_cast<float>(payload.GetExtraDouble("height", 512.0));
        const bool openAfter = payload.GetExtraBool("openAfterCreate", true);
        return CreateNewMotionAsset(folder, name, w, h, openAfter, nullptr);
    });
    reg("motion_create_anim2d", [this](const EditorCommandPayload& payload) {
        const std::string folder = payload.GetExtraString("targetFolder", "anims");
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name");
        const float ppu = static_cast<float>(payload.GetExtraDouble("ppu", 100.0));
        const float fps = static_cast<float>(payload.GetExtraDouble("fps", 12.0));
        const bool openAfter = payload.GetExtraBool("openAfterCreate", true);
        return CreateNewAnim2dAsset(folder, name, ppu, fps, openAfter, nullptr);
    });
    reg("motion_set_dir32", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::int32_t d = static_cast<std::int32_t>(payload.GetExtraInt("dir", static_cast<std::int64_t>(std::lround(payload.floatVal))));
        if (!motionEditor_.SetAnim2DDirectionIndex(d)) return false;
        SyncMotionStageToUi();
        SyncMotionTimelineToUi();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_toggle_turntable", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        if (payload.extras.count("enabled")) {
            anim2dTurntableActive_ = payload.GetExtraBool("enabled", !anim2dTurntableActive_);
        } else {
            anim2dTurntableActive_ = !anim2dTurntableActive_;
        }
        anim2dTurntableAccumSec_ = 0.0f;
        SyncMotionStageToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("anim2d_select_visual_frame", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::int32_t vtIdx = static_cast<std::int32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("vtIndex", 0)));
        const std::int32_t fi = static_cast<std::int32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("frameIndex", 0)));
        anim2dSelectedKeyframeIdx_ = -1;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = vtIdx;
        anim2dSelectedVisualFrameIdx_ = fi;
        const float startSec = motionEditor_.Anim2dFrameStartTime(ci, static_cast<std::uint32_t>(fi), static_cast<std::uint32_t>(vtIdx));
        (void)motionEditor_.ScrubActiveClip(startSec + 0.0005f, nullptr);
        SyncMotionTimelineToUi();
        SyncMotionPlaybackTickToUi();
        SyncAnim2dAtlasSlicesToUi();
        SyncInspectorToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_toggle_preview_flipx", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        if (payload.extras.count("flipX")) {
            anim2dPreviewFlipX_ = payload.GetExtraBool("flipX", !anim2dPreviewFlipX_);
        } else {
            anim2dPreviewFlipX_ = !anim2dPreviewFlipX_;
        }
        SyncMotionStageToUi();
        SyncMotionTimelineToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_set_frame_dur", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t clipIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("vtIndex", 0)));
        const std::uint32_t frameIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("frameIndex", 0)));
        const int editPhase = static_cast<int>(payload.GetExtraInt("editPhase", 0));
        const float dur = std::max(0.01f, static_cast<float>(payload.GetExtraDouble("duration", payload.floatVal)));
        const std::string mkey = (editPhase == 1 || editPhase == 2)
            ? ("anim2d_fdur_" + std::to_string(clipIdx) + "_" + std::to_string(vtIdx) + "_" + std::to_string(frameIdx))
            : std::string{};
        if (!motionEditor_.SetVisualFrameDurationAnim2D(clipIdx, vtIdx, frameIdx, dur, mkey)) return false;
        if (editPhase == 1) {
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline);
        } else {
            transactionBus_.BreakCoalesceChain();
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
            SyncUndoHistoryToUi();
        }
        return true;
    });
    reg("anim2d_append_slice_frame", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const auto* asset = motionEditor_.GetAnim2DAsset();
        if (!asset || asset->clips.empty()) return false;
        const std::uint32_t clipIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        if (clipIdx >= asset->clips.size()) return false;
        const auto slices = DecodeAtlasSliceSelection(payload);
        if (slices.empty()) return false;
        const auto& clip = asset->clips[clipIdx];
        const std::uint32_t vtIdx = payload.extras.count("vtIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("vtIndex", 0)))
            : ((anim2dSelectedFocusKind_ == "visual_track" && anim2dSelectedVisualTrackIdx_ >= 0 &&
                static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_) < clip.visualTracks.size())
                   ? static_cast<std::uint32_t>(anim2dSelectedVisualTrackIdx_)
                   : 0u);
        const bool replaceCur = payload.GetExtraBool("replace", payload.boolVal);
        const bool autoPattern = payload.GetExtraBool("autoPattern", false);
        const float dur = static_cast<float>(payload.GetExtraDouble("duration", 0.0));
        std::uint32_t replaceIndex = MOTION_EDITOR_INVALID_INDEX;
        if (replaceCur && vtIdx < clip.visualTracks.size() && !clip.visualTracks[vtIdx].frames.empty()) {
            replaceIndex = motionEditor_.Anim2dFrameIndexAtTime(clipIdx, motionEditor_.CurrentTime(), vtIdx);
            if (payload.extras.count("replaceFrame") != 0u) {
                const auto fr = payload.GetExtraInt("replaceFrame", -1);
                if (fr < 0 || static_cast<std::size_t>(fr) >= clip.visualTracks[vtIdx].frames.size()) return false;
                replaceIndex = static_cast<std::uint32_t>(fr);
            }
        }
        std::string slotName = payload.GetExtraString("slot");
        if (slotName.empty() && clipIdx == motionEditor_.ActiveClipIndex() && !activeAtlasSlicerTexPath_.empty()) {
            for (const auto& sl : asset->slots) {
                if (sl.baseColorPath == activeAtlasSlicerTexPath_) { slotName = sl.name; break; }
            }
        }
        std::uint32_t lastFrame = 0u;
        const bool isMultiDir = (clip.dirMode != aero_engine::anim2d::Anim2DDirectionMode::Single &&
                                 clip.dirMode != aero_engine::anim2d::Anim2DDirectionMode::FlipX2Way);
        const std::uint32_t curDirSlot = motionEditor_.Anim2dCurrentDirSlot(clipIdx);
        if (replaceCur && !autoPattern && isMultiDir && curDirSlot > 0u &&
            replaceIndex != MOTION_EDITOR_INVALID_INDEX && vtIdx < clip.visualTracks.size()) {
            bool anyOk = false;
            std::uint32_t cursor = replaceIndex;
            for (const auto& sl : slices) {
                if (cursor >= clip.visualTracks[vtIdx].frames.size()) break;
                aero_engine::anim2d::Anim2DVisualDirOverride ov{};
                ov.dirIndex = static_cast<std::int32_t>(curDirSlot);
                ov.frameIndex = static_cast<std::int32_t>(cursor);
                ov.sliceName = sl;
                if (motionEditor_.UpsertVisualDirOverrideAnim2D(clipIdx, vtIdx, ov)) {
                    anyOk = true;
                    lastFrame = cursor;
                }
                ++cursor;
            }
            if (!anyOk) return false;
        } else {
            if (!motionEditor_.ApplyAtlasSlicesAnim2D(clipIdx, vtIdx, slices, replaceIndex, slotName, dur, autoPattern, &lastFrame)) {
                return false;
            }
        }
        if (!replaceCur && clipIdx == motionEditor_.ActiveClipIndex()) {
            const float startSec = motionEditor_.Anim2dFrameStartTime(clipIdx, lastFrame, vtIdx);
            (void)motionEditor_.ScrubActiveClip(startSec + 0.0005f, nullptr);
        }
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_move_frame", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t clipIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("vtIndex", 0)));
        const std::uint32_t fromIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("fromIndex", 0)));
        const std::uint32_t toIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("toIndex", 0)));
        if (!motionEditor_.MoveVisualFrameAnim2D(clipIdx, vtIdx, fromIdx, toIdx)) return false;
        const float startSec = motionEditor_.Anim2dFrameStartTime(clipIdx, toIdx, vtIdx);
        (void)motionEditor_.ScrubActiveClip(startSec + 0.0005f, nullptr);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_sub_anim", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t clipIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || clipIdx >= a2->clips.size()) return false;
        std::string subPath = !payload.assetPath.empty() ? payload.assetPath : payload.GetExtraString("asset");
        if (subPath.empty()) subPath = payload.textPayload;
        if (subPath.empty()) return false;
        for (char& ch : subPath) if (ch == '\\') ch = '/';

        float subDur = 0.24f;
        std::string subClip = payload.GetExtraString("subClip");
        std::filesystem::path absSub = U8Path(subPath);
        if (!absSub.is_absolute() && !assetDb_.ProjectRoot().empty()) {
            absSub = (assetDb_.ProjectRoot() / absSub).lexically_normal();
        }
        aero_engine::anim2d::Anim2DControllerAsset subAsset{};
        if (aero_engine::anim2d::Anim2DControllerAsset::LoadFromFile(absSub, subAsset, nullptr) && !subAsset.clips.empty()) {
            std::uint32_t scIdx = 0u;
            if (!subClip.empty()) {
                const auto found = subAsset.FindClipIndex(subClip);
                if (found < subAsset.clips.size()) scIdx = found;
            } else {
                subClip = subAsset.clips[0].name;
            }
            if (subAsset.clips[scIdx].cachedDurationSec > 0.02f) subDur = subAsset.clips[scIdx].cachedDurationSec;
            anim2dSubAnimCache_[subPath] = std::make_shared<aero_engine::anim2d::Anim2DControllerAsset>(std::move(subAsset));
        }

        aero_engine::anim2d::Anim2DVisualTrackDef vt{};
        const std::string stem = ToUtf8GenericStr(U8Path(subPath).stem());
        vt.name = payload.GetExtraString("name", stem.empty() ? "SubAnim" : stem);
        vt.attachMountName = payload.GetExtraString("mount");
        vt.sortingOrderOffset = static_cast<std::int32_t>(payload.GetExtraInt("order", 2));
        aero_engine::anim2d::Anim2DVisualFrameDef vf{};
        vf.startTimeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", motionEditor_.CurrentTime())));
        vf.durationSec = std::max(0.02f, subDur);
        vf.texturePath = subPath;
        vf.sliceName = subClip;
        vt.frames.push_back(std::move(vf));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddVisualTrackAnim2D(clipIdx, vt, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_spawn_action", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t clipIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || clipIdx >= a2->clips.size()) return false;
        std::string spawnPath = !payload.assetPath.empty() ? payload.assetPath : payload.GetExtraString("target");
        if (spawnPath.empty()) spawnPath = payload.textPayload;
        if (spawnPath.empty()) return false;
        for (char& ch : spawnPath) if (ch == '\\') ch = '/';

        aero_engine::anim2d::Anim2DEventKey ev{};
        const std::string stem = ToUtf8GenericStr(U8Path(spawnPath).stem());
        ev.name = "Spawn_" + (stem.empty() ? std::string("FX") : stem);
        ev.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime())));
        ev.spawnAsset = spawnPath;
        ev.spawnMount = payload.GetExtraString("mount", payload.GetExtraString("socket"));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddEventKeyFullAnim2D(clipIdx, ev, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "event";
        anim2dSelectedEventIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_drop_asset", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        std::string relPath = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (relPath.empty()) return false;
        for (char& ch : relPath) if (ch == '\\') ch = '/';
        std::string low = relPath;
        for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        const std::string zone = payload.GetExtraString("zone", "stage");
        const float dropT = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime())));

        if (low.size() >= 7u && low.compare(low.size() - 7u, 7u, ".anim2d") == 0) {
            EditorCommandPayload subPl{};
            subPl.assetPath = relPath;
            if (zone == "events") {
                subPl.SetExtraDouble("timeSec", dropT);
                return ExecuteCommand("anim2d_add_spawn_action", subPl);
            }
            subPl.SetExtraDouble("start", dropT);
            return ExecuteCommand("anim2d_add_sub_anim", subPl);
        }
        if (low.size() >= 7u && (low.compare(low.size() - 7u, 7u, ".ascene") == 0 || low.compare(low.size() - 8u, 8u, ".aprefab") == 0)) {
            EditorCommandPayload spPl{};
            spPl.assetPath = relPath;
            spPl.SetExtraDouble("timeSec", dropT);
            return ExecuteCommand("anim2d_add_spawn_action", spPl);
        }
        if ((low.size() >= 4u && low.compare(low.size() - 4u, 4u, ".wav") == 0) ||
            (low.size() >= 4u && low.compare(low.size() - 4u, 4u, ".ogg") == 0)) {
            EditorCommandPayload sndPl{};
            sndPl.SetExtraString("audioPath", relPath);
            sndPl.SetExtraDouble("timeSec", dropT);
            return ExecuteCommand("anim2d_add_audio", sndPl);
        }
        if (low.size() >= 3u && low.compare(low.size() - 3u, 3u, ".rs") == 0) {
            if (!motionEditor_.SetControllerScriptAnim2D(relPath)) return false;
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            return true;
        }
        return false;
    });
    reg("anim2d_select_overlay", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::int32_t rawIdx = static_cast<std::int32_t>(payload.GetExtraInt("overlayIndex", 0));
        anim2dSelectedKeyframeIdx_ = -1;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = (rawIdx >= 10000) ? (rawIdx - 10000) : rawIdx;
        SyncMotionHierarchyToUi();
        SyncMotionTimelineToUi();
        SyncAnim2dAtlasSlicesToUi();
        SyncInspectorToUi();
        return true;
    });
    reg("anim2d_select_collider", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::int32_t rawIdx = static_cast<std::int32_t>(payload.GetExtraInt("colliderIndex", 0));
        anim2dSelectedKeyframeIdx_ = -1;
        anim2dSelectedFocusKind_ = "mount";
        anim2dSelectedMountIdx_ = (rawIdx >= 10000) ? (rawIdx - 10000) : rawIdx;
        SyncMotionHierarchyToUi();
        SyncMotionTimelineToUi();
        SyncInspectorToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_add_visual_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        aero_engine::anim2d::Anim2DVisualTrackDef vt{};
        vt.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Layer_" + std::to_string(a2->clips[ci].visualTracks.size() + 1u));
        vt.slotName = payload.GetExtraString("slot", a2->clips[ci].defaultSlot.empty() ? a2->defaultSlot : a2->clips[ci].defaultSlot);
        vt.attachMountName = payload.GetExtraString("mount");
        vt.sortingOrderOffset = static_cast<std::int32_t>(payload.GetExtraInt("order", static_cast<std::int64_t>(a2->clips[ci].visualTracks.size()) + 1));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddVisualTrackAnim2D(ci, vt, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_mount", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        aero_engine::anim2d::Anim2DMountDef m{};
        const std::int64_t kindVal = std::clamp<std::int64_t>(payload.GetExtraInt("kind", 0), 0, 3);
        m.kind = static_cast<aero_engine::anim2d::Anim2DMountKind>(kindVal);
        const std::string defNm = (m.kind == aero_engine::anim2d::Anim2DMountKind::AnchorPoint)
            ? ("mount_" + std::to_string(a2->clips[ci].mounts.size() + 1u))
            : (m.kind == aero_engine::anim2d::Anim2DMountKind::Hurtbox ? "Hurtbox" : (m.kind == aero_engine::anim2d::Anim2DMountKind::Trigger ? "Trigger" : "Hitbox"));
        m.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", defNm);
        m.startTimeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", 0.0)));
        m.endTimeSec = static_cast<float>(payload.GetExtraDouble("end", -1.0));
        m.byDir = payload.GetExtraBool("byDir", false);
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddMountAnim2D(ci, m, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "mount";
        anim2dSelectedMountIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_audio", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        aero_engine::anim2d::Anim2DAudioDef au{};
        au.audioPath = payload.GetExtraString("audioPath", payload.GetExtraString("target", payload.assetPath));
        au.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", !au.audioPath.empty() ? U8Path(au.audioPath).stem().string() : "SFX");
        au.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime())));
        au.durationSec = std::max(0.02f, static_cast<float>(payload.GetExtraDouble("duration", payload.GetExtraDouble("argY", 0.25))));
        au.volume = std::clamp(static_cast<float>(payload.GetExtraDouble("volume", 1.0)), 0.0f, 2.0f);
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddAudioAnim2D(ci, au, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "audio";
        anim2dSelectedAudioIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_window", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        aero_engine::anim2d::Anim2DWindowDef w{};
        w.kind = static_cast<aero_engine::anim2d::Anim2DWindowKind>(std::clamp<std::int64_t>(payload.GetExtraInt("kind", 0), 0, 4));
        w.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", aero_engine::anim2d::WindowKindToString(w.kind));
        w.tag = payload.GetExtraString("tag");
        w.startTimeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", motionEditor_.CurrentTime())));
        w.endTimeSec = static_cast<float>(payload.GetExtraDouble("end", w.startTimeSec + 0.16f));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddWindowAnim2D(ci, w, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "window";
        anim2dSelectedWindowIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_script_action", [this](const EditorCommandPayload& payload) {
        // Legacy UI button bridge: kind=0 -> Audio Track, kind!=0 -> Event/Window
        const std::int64_t k = payload.GetExtraInt("kind", 0);
        if (k == 0) return ExecuteCommand("anim2d_add_audio", payload);
        if (k == 1) return ExecuteCommand("anim2d_add_window", payload);
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        aero_engine::anim2d::Anim2DEventKey ev{};
        ev.name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("eventName", "OnEvent");
        ev.callMethod = payload.GetExtraString("target");
        ev.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime())));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddEventKeyFullAnim2D(motionEditor_.ActiveClipIndex(), ev, &outIdx)) return false;
        anim2dSelectedFocusKind_ = "event";
        anim2dSelectedEventIdx_ = static_cast<std::int32_t>(outIdx);
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_duplicate_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind", "visual");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        std::uint32_t outIdx = 0u;
        bool ok = false;
        if (kind == "mount") {
            ok = motionEditor_.DuplicateMountAnim2D(ci, idx, ci, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "mount"; anim2dSelectedMountIdx_ = static_cast<std::int32_t>(outIdx); }
        } else if (kind == "audio") {
            ok = motionEditor_.DuplicateAudioAnim2D(ci, idx, ci, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "audio"; anim2dSelectedAudioIdx_ = static_cast<std::int32_t>(outIdx); }
        } else {
            ok = motionEditor_.DuplicateVisualTrackAnim2D(ci, idx, ci, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "visual_track"; anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(outIdx); }
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_copy_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        std::string kind = payload.GetExtraString("kind", "");
        std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        if (kind.empty()) {
            if (anim2dSelectedFocusKind_ == "mount" && anim2dSelectedMountIdx_ >= 0) {
                kind = "mount";
                idx = static_cast<std::uint32_t>(anim2dSelectedMountIdx_);
            } else if (anim2dSelectedFocusKind_ == "audio" && anim2dSelectedAudioIdx_ >= 0) {
                kind = "audio";
                idx = static_cast<std::uint32_t>(anim2dSelectedAudioIdx_);
            } else if (anim2dSelectedFocusKind_ == "window" && anim2dSelectedWindowIdx_ >= 0) {
                kind = "window";
                idx = static_cast<std::uint32_t>(anim2dSelectedWindowIdx_);
            } else {
                kind = "visual";
                idx = static_cast<std::uint32_t>(std::max<std::int32_t>(0, anim2dSelectedVisualTrackIdx_));
            }
        }
        if (kind == "mount" && idx < a2->clips[ci].mounts.size()) {
            anim2dTrackClipboardKind_ = "mount";
            anim2dCopiedMount_ = a2->clips[ci].mounts[idx];
        } else if (kind == "audio" && idx < a2->clips[ci].audios.size()) {
            anim2dTrackClipboardKind_ = "audio";
            anim2dCopiedAudio_ = a2->clips[ci].audios[idx];
        } else if (kind == "window" && idx < a2->clips[ci].windows.size()) {
            anim2dTrackClipboardKind_ = "window";
            anim2dCopiedWindow_ = a2->clips[ci].windows[idx];
        } else if ((kind == "visual" || kind == "body") && idx < a2->clips[ci].visualTracks.size()) {
            anim2dTrackClipboardKind_ = "visual";
            anim2dCopiedVisualTrack_ = a2->clips[ci].visualTracks[idx];
        } else {
            return false;
        }
        SyncMotionTimelineToUi();
        return true;
    });
    reg("anim2d_paste_track", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d() || anim2dTrackClipboardKind_.empty()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        std::uint32_t outIdx = 0u;
        bool ok = false;
        if (anim2dTrackClipboardKind_ == "visual") {
            ok = motionEditor_.AddVisualTrackAnim2D(ci, anim2dCopiedVisualTrack_, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "visual_track"; anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(outIdx); }
        } else if (anim2dTrackClipboardKind_ == "mount") {
            ok = motionEditor_.AddMountAnim2D(ci, anim2dCopiedMount_, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "mount"; anim2dSelectedMountIdx_ = static_cast<std::int32_t>(outIdx); }
        } else if (anim2dTrackClipboardKind_ == "audio") {
            ok = motionEditor_.AddAudioAnim2D(ci, anim2dCopiedAudio_, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "audio"; anim2dSelectedAudioIdx_ = static_cast<std::int32_t>(outIdx); }
        } else if (anim2dTrackClipboardKind_ == "window") {
            ok = motionEditor_.AddWindowAnim2D(ci, anim2dCopiedWindow_, &outIdx);
            if (ok) { anim2dSelectedFocusKind_ = "window"; anim2dSelectedWindowIdx_ = static_cast<std::int32_t>(outIdx); }
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_set_collider_span", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::int64_t raw = payload.GetExtraInt("colliderIndex", 0);
        const std::uint32_t mi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, raw >= 10000 ? raw - 10000 : raw));
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size() || mi >= a2->clips[ci].mounts.size()) return false;
        auto m = a2->clips[ci].mounts[mi];
        const float startS = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", m.startTimeSec)));
        const float rawEnd = static_cast<float>(payload.GetExtraDouble("end", m.endTimeSec < 0.0f ? (startS + 0.12f) : m.endTimeSec));
        m.startTimeSec = startS;
        m.endTimeSec = std::max(startS + 0.02f, rawEnd);
        const std::string mkey = "anim2d_mount_span_" + std::to_string(ci) + "_" + std::to_string(mi);
        const bool ok = motionEditor_.PatchMountAnim2D(ci, mi, m, mkey);
        if (ok) {
            anim2dSelectedFocusKind_ = "mount";
            anim2dSelectedMountIdx_ = static_cast<std::int32_t>(mi);
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_add_clip_hitbox", [this](const EditorCommandPayload& payload) {
        EditorCommandPayload mPl = payload;
        mPl.SetExtraInt("kind", payload.GetExtraInt("role", 0));
        return ExecuteCommand("anim2d_add_mount", mPl);
    });
    reg("anim2d_select_body", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        anim2dSelectedKeyframeIdx_ = -1;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = 0;
        SyncMotionTimelineToUi();
        SyncAnim2dAtlasSlicesToUi();
        SyncInspectorToUi();
        return true;
    });
    reg("anim2d_set_clip_playback", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        if (payload.extras.count("speed")) {
            const float sp = std::clamp(static_cast<float>(payload.GetExtraDouble("speed", 1.0)), 0.1f, 8.0f);
            motionEditor_.SetSpeed(sp);
        }
        if (payload.extras.count("loopMode")) {
            const auto& c = a2->clips[ci];
            const auto lm = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("loopMode", 1), 0, 2));
            if (!motionEditor_.PatchClipAnim2D(ci, c.name, c.groupName, c.defaultSlot, static_cast<std::uint8_t>(c.dirMode), lm, c.fps)) {
                return false;
            }
        }
        SyncMotionToUi();
        SyncMotionPlaybackTickToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_select_script_action", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        anim2dSelectedKeyframeIdx_ = -1;
        const std::int64_t k = payload.GetExtraInt("kind", 0);
        const std::int32_t idx = static_cast<std::int32_t>(payload.GetExtraInt("actionIndex", 0));
        if (k == 1) {
            anim2dSelectedFocusKind_ = "window";
            anim2dSelectedWindowIdx_ = idx;
        } else {
            anim2dSelectedFocusKind_ = "audio";
            anim2dSelectedAudioIdx_ = idx;
        }
        SyncMotionTimelineToUi();
        SyncInspectorToUi();
        return true;
    });
    reg("anim2d_select_event_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        anim2dSelectedKeyframeIdx_ = -1;
        anim2dSelectedFocusKind_ = "event";
        anim2dSelectedEventIdx_ = static_cast<std::int32_t>(payload.GetExtraInt("eventIndex", 0));
        SyncMotionTimelineToUi();
        SyncInspectorToUi();
        return true;
    });
    reg("anim2d_set_track_visible", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        const bool vis = payload.GetExtraBool("visible", true);
        if (!motionEditor_.SetTrackVisibilityAnim2D(ci, kind, idx, vis)) return false;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_track_locked", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        const bool locked = payload.GetExtraBool("locked", false);
        if (!motionEditor_.SetTrackLockedAnim2D(ci, kind, idx, locked)) return false;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_select_track_keyframe", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string kind = payload.GetExtraString("kind", "visual");
        const std::int32_t idx = static_cast<std::int32_t>(payload.GetExtraInt("index", 0));
        const std::int32_t kfi = static_cast<std::int32_t>(payload.GetExtraInt("kfIndex", 0));
        if (kind == "visual" || kind == "body") {
            anim2dSelectedFocusKind_ = "visual_track";
            anim2dSelectedVisualTrackIdx_ = idx;
        } else if (kind == "mount") {
            anim2dSelectedFocusKind_ = "mount";
            anim2dSelectedMountIdx_ = idx;
        } else if (kind == "audio") {
            anim2dSelectedFocusKind_ = "audio";
            anim2dSelectedAudioIdx_ = idx;
        }
        anim2dSelectedKeyframeIdx_ = kfi;
        SyncMotionToUi();
        return true;
    });
    reg("anim2d_add_track_keyframe", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        std::string kind = payload.GetExtraString("kind");
        std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        if (kind.empty()) {
            if (anim2dSelectedFocusKind_ == "mount" && anim2dSelectedMountIdx_ >= 0) {
                kind = "mount"; idx = static_cast<std::uint32_t>(anim2dSelectedMountIdx_);
            } else if (anim2dSelectedFocusKind_ == "audio" && anim2dSelectedAudioIdx_ >= 0) {
                kind = "audio"; idx = static_cast<std::uint32_t>(anim2dSelectedAudioIdx_);
            } else {
                kind = "visual"; idx = static_cast<std::uint32_t>(std::max(0, anim2dSelectedVisualTrackIdx_));
            }
        }
        const float timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", motionEditor_.CurrentTime())));
        const auto& clip = a2->clips[ci];
        aero_engine::anim2d::Anim2DTrackKeyframe fallback{};
        const std::vector<aero_engine::anim2d::Anim2DTrackKeyframe>* existingKfs = nullptr;
        if ((kind == "visual" || kind == "body") && idx < clip.visualTracks.size()) {
            const auto& vt = clip.visualTracks[idx];
            if (!vt.frames.empty()) { fallback.x = vt.frames[0].x; fallback.y = vt.frames[0].y; fallback.rotationDeg = vt.frames[0].rotationDeg; }
            existingKfs = &vt.keyframes;
        } else if (kind == "mount" && idx < clip.mounts.size()) {
            const auto& m = clip.mounts[idx];
            fallback.x = m.x; fallback.y = m.y; fallback.rotationDeg = m.rotationDeg;
            existingKfs = &m.keyframes;
        } else if (kind == "audio" && idx < clip.audios.size()) {
            fallback.volume = clip.audios[idx].volume;
            existingKfs = &clip.audios[idx].keyframes;
        }
        aero_engine::anim2d::Anim2DTrackKeyframe kf = existingKfs
            ? aero_engine::anim2d::EvaluateTrackKeyframes(*existingKfs, timeSec, fallback)
            : fallback;
        kf.timeSec = timeSec;
        if (payload.extras.count("interp")) {
            kf.interp = static_cast<aero_engine::anim2d::Anim2DKeyframeInterp>(std::clamp<std::int64_t>(payload.GetExtraInt("interp", 0), 0, 4));
        }
        if (payload.extras.count("x")) kf.x = static_cast<float>(payload.GetExtraDouble("x", kf.x));
        if (payload.extras.count("y")) kf.y = static_cast<float>(payload.GetExtraDouble("y", kf.y));
        if (payload.extras.count("rot")) kf.rotationDeg = static_cast<float>(payload.GetExtraDouble("rot", kf.rotationDeg));
        if (payload.extras.count("sx")) kf.scaleX = static_cast<float>(payload.GetExtraDouble("sx", kf.scaleX));
        if (payload.extras.count("sy")) kf.scaleY = static_cast<float>(payload.GetExtraDouble("sy", kf.scaleY));
        if (payload.extras.count("volume")) kf.volume = std::clamp(static_cast<float>(payload.GetExtraDouble("volume", kf.volume)), 0.0f, 2.0f);
        if (payload.extras.count("sliceName")) kf.sliceName = payload.GetExtraString("sliceName");

        std::int32_t outKi = -1;
        if (!motionEditor_.UpsertTrackKeyframeAnim2D(ci, kind, idx, timeSec, kf, &outKi)) return false;
        if (kind == "mount") { anim2dSelectedFocusKind_ = "mount"; anim2dSelectedMountIdx_ = static_cast<std::int32_t>(idx); }
        else if (kind == "audio") { anim2dSelectedFocusKind_ = "audio"; anim2dSelectedAudioIdx_ = static_cast<std::int32_t>(idx); }
        else { anim2dSelectedFocusKind_ = "visual_track"; anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(idx); }
        anim2dSelectedKeyframeIdx_ = outKi;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_patch_track_keyframe", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        const std::string kind = payload.GetExtraString("kind", "visual");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        const std::uint32_t kfi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("kfIndex", anim2dSelectedKeyframeIdx_ < 0 ? 0 : anim2dSelectedKeyframeIdx_)));
        const auto& clip = a2->clips[ci];
        const std::vector<aero_engine::anim2d::Anim2DTrackKeyframe>* kfs = nullptr;
        if ((kind == "visual" || kind == "body") && idx < clip.visualTracks.size()) kfs = &clip.visualTracks[idx].keyframes;
        else if (kind == "mount" && idx < clip.mounts.size()) kfs = &clip.mounts[idx].keyframes;
        else if (kind == "audio" && idx < clip.audios.size()) kfs = &clip.audios[idx].keyframes;
        if (!kfs || kfi >= kfs->size()) return false;
        auto kf = (*kfs)[kfi];
        if (payload.extras.count("timeSec")) kf.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", kf.timeSec)));
        if (payload.extras.count("interp")) {
            kf.interp = static_cast<aero_engine::anim2d::Anim2DKeyframeInterp>(std::clamp<std::int64_t>(payload.GetExtraInt("interp", 0), 0, 5));
        }
        if (payload.extras.count("x")) kf.x = static_cast<float>(payload.GetExtraDouble("x", kf.x));
        if (payload.extras.count("y")) kf.y = static_cast<float>(payload.GetExtraDouble("y", kf.y));
        if (payload.extras.count("rot")) kf.rotationDeg = static_cast<float>(payload.GetExtraDouble("rot", kf.rotationDeg));
        if (payload.extras.count("sx")) kf.scaleX = static_cast<float>(payload.GetExtraDouble("sx", kf.scaleX));
        if (payload.extras.count("sy")) kf.scaleY = static_cast<float>(payload.GetExtraDouble("sy", kf.scaleY));
        if (payload.extras.count("volume")) kf.volume = std::clamp(static_cast<float>(payload.GetExtraDouble("volume", kf.volume)), 0.0f, 2.0f);
        if (payload.extras.count("sliceName")) kf.sliceName = payload.GetExtraString("sliceName");
        const int editPhase = static_cast<int>(payload.GetExtraInt("editPhase", 0));
        // Coalesce both drag ticks (editPhase=1) and final pointer-up (editPhase=2) into ONE undo entry, then break chain!
        const std::string mkey = (editPhase == 1 || editPhase == 2)
            ? ("anim2d_kf_" + std::to_string(ci) + "_" + kind + "_" + std::to_string(idx) + "_" + std::to_string(kfi))
            : std::string{};
        if (!motionEditor_.PatchTrackKeyframeAnim2D(ci, kind, idx, kfi, kf, mkey)) return false;
        if (editPhase == 1) {
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline);
        } else {
            transactionBus_.BreakCoalesceChain();
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
            SyncUndoHistoryToUi();
        }
        return true;
    });
    reg("anim2d_remove_track_keyframe", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind", "visual");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        const std::uint32_t kfi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("kfIndex", 0)));
        if (!motionEditor_.RemoveTrackKeyframeAnim2D(ci, kind, idx, kfi)) return false;
        anim2dSelectedKeyframeIdx_ = -1;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_visual_track_span", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t vi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("vtIndex", 0)));
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size() || vi >= a2->clips[ci].visualTracks.size()) return false;
        auto vt = a2->clips[ci].visualTracks[vi];
        const float startS = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", 0.0)));
        const float endS = std::max(startS + 0.02f, static_cast<float>(payload.GetExtraDouble("end", startS + 0.16f)));
        if (vt.frames.empty()) {
            aero_engine::anim2d::Anim2DVisualFrameDef vf{};
            vf.startTimeSec = startS;
            vf.durationSec = endS - startS;
            vt.frames.push_back(std::move(vf));
        } else {
            const float oldStart = vt.frames.front().startTimeSec;
            const float oldEnd = vt.frames.back().startTimeSec + std::max(0.01f, vt.frames.back().durationSec);
            const float oldSpan = std::max(0.02f, oldEnd - oldStart);
            const float newSpan = std::max(0.02f, endS - startS);
            const float scale = newSpan / oldSpan;
            vt.frames.front().startTimeSec = startS;
            for (auto& vf : vt.frames) {
                vf.durationSec = std::max(0.02f, vf.durationSec * scale);
            }
        }
        const std::string mkey = "anim2d_vt_span_" + std::to_string(ci) + "_" + std::to_string(vi);
        if (!motionEditor_.PatchVisualTrackAnim2D(ci, vi, vt, mkey)) return false;
        anim2dSelectedFocusKind_ = "visual_track";
        anim2dSelectedVisualTrackIdx_ = static_cast<std::int32_t>(vi);
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_script_span", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::int64_t k = payload.GetExtraInt("kind", 0);
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("actionIndex", 0)));
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        if (k == 1) {
            if (idx >= a2->clips[ci].windows.size()) return false;
            auto w = a2->clips[ci].windows[idx];
            w.startTimeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", w.startTimeSec)));
            if (payload.extras.count("end")) w.endTimeSec = std::max(w.startTimeSec + 0.02f, static_cast<float>(payload.GetExtraDouble("end", w.startTimeSec + 0.12f)));
            if (!motionEditor_.PatchWindowAnim2D(ci, idx, w, "anim2d_win_span_" + std::to_string(ci) + "_" + std::to_string(idx))) return false;
            anim2dSelectedFocusKind_ = "window";
            anim2dSelectedWindowIdx_ = static_cast<std::int32_t>(idx);
        } else {
            if (idx >= a2->clips[ci].audios.size()) return false;
            auto au = a2->clips[ci].audios[idx];
            au.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("start", au.timeSec)));
            if (payload.extras.count("end")) au.durationSec = std::max(0.02f, static_cast<float>(payload.GetExtraDouble("end", au.timeSec + 0.25f)) - au.timeSec);
            if (!motionEditor_.PatchAudioAnim2D(ci, idx, au, "anim2d_au_span_" + std::to_string(ci) + "_" + std::to_string(idx))) return false;
            anim2dSelectedFocusKind_ = "audio";
            anim2dSelectedAudioIdx_ = static_cast<std::int32_t>(idx);
        }
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_event_time", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t ei = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("eventIndex", 0)));
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size() || ei >= a2->clips[ci].events.size()) return false;
        auto ev = a2->clips[ci].events[ei];
        ev.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("timeSec", ev.timeSec)));
        if (!motionEditor_.PatchEventKeyFullAnim2D(ci, ei, ev, "anim2d_ev_t_" + std::to_string(ci) + "_" + std::to_string(ei))) return false;
        anim2dSelectedFocusKind_ = "event";
        anim2dSelectedEventIdx_ = static_cast<std::int32_t>(ei);
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_move_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        const int delta = (payload.GetExtraInt("delta", 1) < 0) ? -1 : 1;
        bool ok = false;
        if (kind == "visual") ok = motionEditor_.MoveVisualTrackAnim2D(ci, idx, delta);
        else if (kind == "mount") ok = motionEditor_.MoveMountAnim2D(ci, idx, delta);
        else if (kind == "audio") ok = motionEditor_.MoveAudioAnim2D(ci, idx, delta);
        else if (kind == "window") ok = motionEditor_.MoveWindowAnim2D(ci, idx, delta);
        else if (kind == "event") ok = motionEditor_.MoveEventKeyAnim2D(ci, idx, delta);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_rename_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || ci >= a2->clips.size()) return false;
        const std::string kind = payload.GetExtraString("kind");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        std::string newName = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name");
        if (newName.empty()) return false;
        bool ok = false;
        if ((kind == "visual" || kind == "body") && idx < a2->clips[ci].visualTracks.size()) {
            auto vt = a2->clips[ci].visualTracks[idx];
            vt.name = std::move(newName);
            ok = motionEditor_.PatchVisualTrackAnim2D(ci, idx, vt);
        } else if (kind == "mount" && idx < a2->clips[ci].mounts.size()) {
            auto m = a2->clips[ci].mounts[idx];
            m.name = std::move(newName);
            ok = motionEditor_.PatchMountAnim2D(ci, idx, m);
        } else if (kind == "audio" && idx < a2->clips[ci].audios.size()) {
            auto au = a2->clips[ci].audios[idx];
            au.name = std::move(newName);
            ok = motionEditor_.PatchAudioAnim2D(ci, idx, au);
        } else if (kind == "window" && idx < a2->clips[ci].windows.size()) {
            auto w = a2->clips[ci].windows[idx];
            w.name = std::move(newName);
            ok = motionEditor_.PatchWindowAnim2D(ci, idx, w);
        } else if (kind == "event" && idx < a2->clips[ci].events.size()) {
            auto ev = a2->clips[ci].events[idx];
            ev.name = std::move(newName);
            ok = motionEditor_.PatchEventKeyFullAnim2D(ci, idx, ev);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_remove_track", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::string kind = payload.GetExtraString("kind");
        const std::uint32_t idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("index", 0)));
        bool ok = false;
        if (kind == "visual" || kind == "body") ok = motionEditor_.RemoveVisualTrackAnim2D(ci, idx);
        else if (kind == "mount") ok = motionEditor_.RemoveMountAnim2D(ci, idx);
        else if (kind == "audio") ok = motionEditor_.RemoveAudioAnim2D(ci, idx);
        else if (kind == "window") ok = motionEditor_.RemoveWindowAnim2D(ci, idx);
        else if (kind == "event") ok = motionEditor_.RemoveEventKey(ci, idx);
        if (ok) {
            anim2dSelectedKeyframeIdx_ = -1;
            anim2dSelectedFocusKind_ = "clip";
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
        }
        return ok;
    });
    reg("anim2d_patch_script_action", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        const std::uint32_t clipIdx = motionEditor_.ActiveClipIndex();
        if (!a2 || clipIdx >= a2->clips.size()) return false;
        const auto& clip = a2->clips[clipIdx];
        const std::int64_t kind = payload.GetExtraInt("kind", 0);
        const auto idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("actionIndex", 0)));
        const std::string target = payload.GetExtraString("target", "");
        const std::string name = payload.GetExtraString("name", "");
        bool ok = false;
        if (kind == 1 && idx < clip.windows.size()) {
            auto w = clip.windows[idx];
            if (!target.empty()) w.tag = target;
            if (!name.empty()) w.name = name;
            ok = motionEditor_.PatchWindowAnim2D(clipIdx, idx, w);
        } else if (kind == 3 || (idx >= clip.audios.size() && anim2dSelectedEventIdx_ >= 0 && static_cast<std::size_t>(anim2dSelectedEventIdx_) < clip.events.size())) {
            const std::uint32_t evIdx = (kind == 3 && idx < clip.events.size())
                ? idx
                : static_cast<std::uint32_t>(std::max(0, anim2dSelectedEventIdx_));
            if (evIdx < clip.events.size()) {
                auto ev = clip.events[evIdx];
                if (!target.empty()) ev.callMethod = target;
                if (!name.empty()) ev.name = name;
                ok = motionEditor_.PatchEventKeyFullAnim2D(clipIdx, evIdx, ev);
            }
        } else if (idx < clip.audios.size()) {
            auto au = clip.audios[idx];
            if (!target.empty()) au.audioPath = target;
            if (!name.empty()) au.name = name;
            ok = motionEditor_.PatchAudioAnim2D(clipIdx, idx, au);
        }
        if (!ok) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_script_action", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t clipIdx = motionEditor_.ActiveClipIndex();
        const std::int64_t k = payload.GetExtraInt("kind", 0);
        const auto idx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("actionIndex", 0)));
        const bool ok = (k == 1)
            ? motionEditor_.RemoveWindowAnim2D(clipIdx, idx)
            : motionEditor_.RemoveAudioAnim2D(clipIdx, idx);
        if (!ok) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_select_event", [this](const EditorCommandPayload& payload) {
        anim2dSelectedEventIdx_ = static_cast<std::int32_t>(payload.GetExtraInt("eventIndex", 0));
        SyncAnim2dEventScriptsToUi();
        return true;
    });
    reg("anim2d_open_controller_script", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || a2->controllerScript.empty()) return false;
        EditorCommandPayload openPl;
        openPl.assetPath = a2->controllerScript;
        if (ExecuteCommand("open_asset", openPl)) return true;
        if (!assetDb_.ProjectRoot().empty()) {
            std::filesystem::path p = U8Path(a2->controllerScript);
            if (!p.is_absolute()) p = (assetDb_.ProjectRoot() / p).lexically_normal();
            std::error_code ec;
            if (std::filesystem::is_regular_file(p, ec)) {
                activeEditorMode_ = EditorContextMode::Script;
                OpenScriptInTab(p, true);
                return true;
            }
        }
        return false;
    });
    reg("anim2d_select_nav_item", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string kind = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("kind", "clip");
        if (kind == "actor") {
            motionStageMode_ = MotionStageMode::Animate;
            anim2dCanvasKind_ = "actor";
            anim2dSelectedFocusKind_ = "actor";
            inspectorShowingMotionState_ = false;
            (void)motionEditor_.SelectNode(0u);
        } else if (kind == "script") {
            motionStageMode_ = MotionStageMode::Animate;
            anim2dCanvasKind_ = "clip";
            anim2dSelectedFocusKind_ = "script";
            inspectorShowingMotionState_ = false;
        } else if (kind == "tree") {
            const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", 0)));
            (void)motionEditor_.SelectLayer(li);
            motionStageMode_ = MotionStageMode::StateMachine;
            anim2dCanvasKind_ = "tree";
            anim2dSelectedBlendSpaceStateIdx_ = -1;
            anim2dSelectedBlendPointIdx_ = -1;
            inspectorShowingMotionState_ = true;
        } else if (kind == "blendspace2d") {
            const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
            const std::int32_t si = static_cast<std::int32_t>(payload.GetExtraInt("stateIndex", -1));
            (void)motionEditor_.SelectLayer(li);
            if (si >= 0) {
                (void)motionEditor_.SelectState(static_cast<std::uint32_t>(si));
            }
            motionStageMode_ = MotionStageMode::StateMachine;
            anim2dCanvasKind_ = "blendspace2d";
            anim2dSelectedBlendSpaceStateIdx_ = si;
            anim2dSelectedBlendPointIdx_ = -1;
            inspectorShowingMotionState_ = true;
        } else {
            const std::uint32_t ci = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)));
            motionScrubForceSeek_ = true;
            (void)motionEditor_.SelectClip(ci);
            motionStageMode_ = MotionStageMode::Animate;
            anim2dCanvasKind_ = "clip";
            anim2dSelectedFocusKind_ = "clip";
            inspectorShowingMotionState_ = false;
        }
        SyncMotionToUi();
        SyncMotionPlaybackTickToUi();
        return true;
    });
    reg("anim2d_set_layer_config", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerIndex", 1)));
        const auto* a2 = motionEditor_.GetAnim2DAsset();
        if (!a2 || li >= a2->layers.size()) return false;
        const auto& cur = a2->layers[li];
        const bool en = payload.extras.count("enabled") ? payload.GetExtraBool("enabled", cur.enabled) : cur.enabled;
        const float w = payload.extras.count("weight") ? static_cast<float>(payload.GetExtraDouble("weight", cur.defaultWeight)) : cur.defaultWeight;
        const auto bm = static_cast<std::uint8_t>(payload.extras.count("blendMode")
            ? std::clamp<std::int64_t>(payload.GetExtraInt("blendMode", static_cast<int>(cur.blendMode)), 0, 1)
            : static_cast<std::uint8_t>(cur.blendMode));
        if (!motionEditor_.SetLayerConfigAnim2D(li, en, w, bm)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_blendspace2d", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Locomotion2D");
        const std::string px = payload.GetExtraString("paramX", "MoveX");
        const std::string py = payload.GetExtraString("paramY", "MoveY");
        const float ex = static_cast<float>(payload.GetExtraDouble("x", 240.0));
        const float ey = static_cast<float>(payload.GetExtraDouble("y", 140.0));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddBlendSpace2DStateAnim2D(li, name, px, py, ex, ey, &outIdx)) return false;
        (void)motionEditor_.SelectLayer(li);
        (void)motionEditor_.SelectState(outIdx);
        motionStageMode_ = MotionStageMode::StateMachine;
        anim2dCanvasKind_ = "blendspace2d";
        anim2dSelectedBlendSpaceStateIdx_ = static_cast<std::int32_t>(outIdx);
        anim2dSelectedBlendPointIdx_ = -1;
        inspectorShowingMotionState_ = true;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_blendspace_params", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("stateIndex", std::max(0, anim2dSelectedBlendSpaceStateIdx_))));
        const std::string px = payload.GetExtraString("paramX");
        const std::string py = payload.GetExtraString("paramY");
        if (!motionEditor_.SetBlendSpace2DParamsAnim2D(li, si, px, py)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_blend_point", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("stateIndex", std::max(0, anim2dSelectedBlendSpaceStateIdx_))));
        const std::int32_t pi = static_cast<std::int32_t>(payload.GetExtraInt("pointIndex", -1));
        if (payload.GetExtraBool("selectOnly", false)) {
            anim2dSelectedBlendPointIdx_ = pi;
            SyncAnim2dBlendSpaceToUi();
            return true;
        }
        const std::string clipName = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("clip");
        const float x = static_cast<float>(payload.GetExtraDouble("x", 0.0));
        const float y = static_cast<float>(payload.GetExtraDouble("y", 0.0));
        const bool flipX = payload.GetExtraBool("flipX", false);
        if (!motionEditor_.AddOrPatchBlendPoint2DAnim2D(li, si, pi, clipName, x, y, flipX)) return false;
        if (pi >= 0) anim2dSelectedBlendPointIdx_ = pi;
        else if (const auto* a2 = motionEditor_.GetAnim2DAsset(); a2 && li < a2->layers.size() && si < a2->layers[li].states.size()) {
            anim2dSelectedBlendPointIdx_ = static_cast<std::int32_t>(a2->layers[li].states[si].blendPoints.size()) - 1;
        }
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_blend_point", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("stateIndex", std::max(0, anim2dSelectedBlendSpaceStateIdx_))));
        const std::uint32_t pi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("pointIndex", 0)));
        if (!motionEditor_.RemoveBlendPoint2DAnim2D(li, si, pi)) return false;
        anim2dSelectedBlendPointIdx_ = -1;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_apply_blend_preset", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("stateIndex", std::max(0, anim2dSelectedBlendSpaceStateIdx_))));
        const auto preset = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("presetKind", 0), 0, 2));
        if (!motionEditor_.ApplyBlendSpace2DPresetAnim2D(li, si, preset)) return false;
        anim2dSelectedBlendPointIdx_ = -1;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_duplicate_clip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.DuplicateClipAnim2D(ci, &outIdx)) return false;
        (void)motionEditor_.SelectClip(outIdx);
        motionStageMode_ = MotionStageMode::Animate;
        anim2dCanvasKind_ = "clip";
        anim2dSelectedFocusKind_ = "clip";
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_drop_clip_to_sm", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(motionEditor_.ActiveClipIndex()))));
        const auto clips = motionEditor_.GetClips();
        if (ci >= clips.size()) return false;
        const std::uint32_t li = motionEditor_.ActiveLayerIndex();
        std::uint32_t outStateIdx = MOTION_EDITOR_INVALID_INDEX;
        if (!motionEditor_.AddState(li, clips[ci].name, ci, 3u, &outStateIdx)) return false;
        const float nx = static_cast<float>(payload.GetExtraDouble("x", 220.0));
        const float ny = static_cast<float>(payload.GetExtraDouble("y", 140.0));
        motionEditor_.SetStateGraphNodePosition(li, outStateIdx, nx, ny);
        (void)motionEditor_.SelectState(outStateIdx);
        inspectorShowingMotionState_ = true;
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_drop_clip_to_blend", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("clipIndex", static_cast<std::int64_t>(motionEditor_.ActiveClipIndex()))));
        const auto clips = motionEditor_.GetClips();
        if (ci >= clips.size()) return false;
        const std::uint32_t li = motionEditor_.ActiveLayerIndex();
        if (anim2dSelectedBlendSpaceStateIdx_ < 0) return false;
        const std::uint32_t si = static_cast<std::uint32_t>(anim2dSelectedBlendSpaceStateIdx_);
        const float bx = static_cast<float>(payload.GetExtraDouble("x", 0.0));
        const float by = static_cast<float>(payload.GetExtraDouble("y", 0.0));
        const bool flipX = payload.GetExtraBool("flipX", false);
        if (!motionEditor_.AddOrPatchBlendPoint2DAnim2D(li, si, -1, clips[ci].name, bx, by, flipX)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });

    // ---- Anim2D v4 Pro Authoring Commands (Curves, RootMotion, Bulk Ops, Matrix CRUD, SubSM/BS1D, WorkArea, Audio Preview) ----
    reg("anim2d_upsert_curve_key", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIndex", std::max(0, anim2dSelectedVisualTrackIdx_))));
        const std::string chStr = payload.GetExtraString("channel", "Opacity");
        const auto ch = aero_engine::anim2d::CurveChannelFromString(chStr);
        const std::int32_t replaceKeyIdx = payload.extras.count("keyIndex")
            ? static_cast<std::int32_t>(payload.GetExtraInt("keyIndex", -1))
            : -1;
        aero_engine::anim2d::Anim2DCurveKey key{};
        key.timeSec = std::max(0.0f, static_cast<float>(payload.GetExtraDouble("time", motionEditor_.CurrentTime())));
        key.value = static_cast<float>(payload.GetExtraDouble("value", payload.floatVal));
        key.interp = aero_engine::anim2d::KeyframeInterpFromString(payload.GetExtraString("interp", "Bezier"));
        key.outTangentX = std::clamp(static_cast<float>(payload.GetExtraDouble("outTx", 0.33)), 0.0f, 1.0f);
        key.outTangentY = std::clamp(static_cast<float>(payload.GetExtraDouble("outTy", 0.33)), -2.0f, 3.0f);
        key.inTangentX = std::clamp(static_cast<float>(payload.GetExtraDouble("inTx", 0.67)), 0.0f, 1.0f);
        key.inTangentY = std::clamp(static_cast<float>(payload.GetExtraDouble("inTy", 0.67)), -2.0f, 3.0f);
        const int editPhase = static_cast<int>(payload.GetExtraInt("editPhase", 0));
        const std::string mkey = (editPhase == 1 || editPhase == 2)
            ? ("anim2d_ck_" + std::to_string(ci) + "_" + std::to_string(vtIdx) + "_" + chStr + "_" + std::to_string(replaceKeyIdx))
            : std::string{};
        bool ok = false;
        if (ch == aero_engine::anim2d::Anim2DCurveChannel::RootX || ch == aero_engine::anim2d::Anim2DCurveChannel::RootY) {
            ok = motionEditor_.UpsertRootMotionKeyAnim2D(ci, ch, key, mkey, replaceKeyIdx);
        } else {
            ok = motionEditor_.UpsertVisualCurveKeyAnim2D(ci, vtIdx, ch, key, mkey, replaceKeyIdx);
        }
        if (!ok) return false;
        if (editPhase == 1) {
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline);
        } else {
            transactionBus_.BreakCoalesceChain();
            SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
            SyncUndoHistoryToUi();
        }
        return true;
    });
    reg("anim2d_remove_curve_key", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIndex", std::max(0, anim2dSelectedVisualTrackIdx_))));
        const auto ch = aero_engine::anim2d::CurveChannelFromString(payload.GetExtraString("channel", "Opacity"));
        const std::uint32_t ki = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("keyIndex", 0)));
        bool ok = false;
        if (ch == aero_engine::anim2d::Anim2DCurveChannel::RootX || ch == aero_engine::anim2d::Anim2DCurveChannel::RootY) {
            ok = motionEditor_.RemoveRootMotionKeyAnim2D(ci, ch, ki);
        } else {
            ok = motionEditor_.RemoveVisualCurveKeyAnim2D(ci, vtIdx, ch, ki);
        }
        if (!ok) return false;
        SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_retime_range", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const float r0 = static_cast<float>(payload.GetExtraDouble("startSec", 0.0));
        const float r1 = static_cast<float>(payload.GetExtraDouble("endSec", 1.0));
        const float scale = static_cast<float>(payload.GetExtraDouble("timeScale", 1.0));
        if (!motionEditor_.BulkRetimeRangeAnim2D(ci, r0, r1, scale)) return false;
        SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_upsert_root_motion_key", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::string chStr = payload.GetExtraString("channel", "RootX");
        const auto ch = (chStr == "RootY" || chStr == "y")
            ? aero_engine::anim2d::Anim2DCurveChannel::RootY
            : aero_engine::anim2d::Anim2DCurveChannel::RootX;
        aero_engine::anim2d::Anim2DCurveKey key{};
        key.timeSec = static_cast<float>(payload.GetExtraDouble("time", motionEditor_.CurrentTime()));
        key.value = static_cast<float>(payload.GetExtraDouble("value", payload.floatVal));
        key.interp = aero_engine::anim2d::KeyframeInterpFromString(payload.GetExtraString("interp", "EaseOut"));
        if (!motionEditor_.UpsertRootMotionKeyAnim2D(ci, ch, key)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_root_motion_key", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::string chStr = payload.GetExtraString("channel", "RootX");
        const auto ch = (chStr == "RootY" || chStr == "y")
            ? aero_engine::anim2d::Anim2DCurveChannel::RootY
            : aero_engine::anim2d::Anim2DCurveChannel::RootX;
        const std::uint32_t ki = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("keyIndex", 0)));
        if (!motionEditor_.RemoveRootMotionKeyAnim2D(ci, ch, ki)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_bulk_align_pivot", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIndex", std::max(0, anim2dSelectedVisualTrackIdx_))));
        const float px = static_cast<float>(payload.GetExtraDouble("pivotX", 0.5));
        const float py = static_cast<float>(payload.GetExtraDouble("pivotY", 0.0));
        if (!motionEditor_.BulkAlignTrackPivotsAnim2D(ci, vtIdx, px, py)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_bulk_offset_frames", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIndex", std::max(0, anim2dSelectedVisualTrackIdx_))));
        const float dx = static_cast<float>(payload.GetExtraDouble("deltaX", 0.0));
        const float dy = static_cast<float>(payload.GetExtraDouble("deltaY", 0.0));
        if (!motionEditor_.BulkOffsetTrackFramesAnim2D(ci, vtIdx, dx, dy)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_bulk_retime_clip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const float ts = static_cast<float>(payload.GetExtraDouble("timeScale", payload.floatVal > 0.01f ? payload.floatVal : 1.0f));
        if (!motionEditor_.BulkRetimeClipAnim2D(ci, ts)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_slot", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "SlotNew");
        const std::string base = payload.GetExtraString("base", "");
        const std::string normal = payload.GetExtraString("normal", "");
        const std::string emissive = payload.GetExtraString("emissive", "");
        const std::string mask = payload.GetExtraString("mask", "");
        const bool packed = payload.GetExtraBool("packed", false);
        const bool lit2d = payload.GetExtraBool("lit2D", true);
        const bool maskTint = payload.GetExtraBool("useMaskTint", false);
        const auto bm = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("blendMode", 0), 0, 2));
        const auto* atlas = base.empty() ? nullptr : LoadCachedViewportTexture(base);
        const bool sliced = atlas && atlas->img.Valid() && !atlas->imp.slices.empty();
        if (!motionEditor_.AddOrPatchSlotAnim2D(name, base, normal, emissive, mask, packed, lit2d, maskTint, bm, sliced)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_slot", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("slotIndex", 0)));
        if (!motionEditor_.RemoveSlotAnim2D(si)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_upsert_skin_override", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string skin = payload.GetExtraString("skin", "AltSkin");
        aero_engine::anim2d::Anim2DSkinOverride ov{};
        ov.slotName = payload.GetExtraString("slot", "Body");
        ov.baseColorPath = payload.GetExtraString("base", "");
        ov.normalMapPath = payload.GetExtraString("normal", "");
        ov.emissiveMapPath = payload.GetExtraString("emissive", "");
        ov.hasTint = payload.GetExtraBool("hasTint", false);
        ov.tintR = static_cast<float>(payload.GetExtraDouble("tintR", 1.0));
        ov.tintG = static_cast<float>(payload.GetExtraDouble("tintG", 1.0));
        ov.tintB = static_cast<float>(payload.GetExtraDouble("tintB", 1.0));
        ov.tintA = static_cast<float>(payload.GetExtraDouble("tintA", 1.0));
        if (!motionEditor_.UpsertSkinSlotOverrideAnim2D(skin, ov)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_skin_override", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string skin = payload.GetExtraString("skin", "");
        const std::string slot = payload.GetExtraString("slot", "");
        if (!motionEditor_.RemoveSkinSlotOverrideAnim2D(skin, slot)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_preview_skin", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string skin = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name", payload.GetExtraString("skin", ""));
        if (!motionEditor_.SetPreviewSkinAnim2D(skin)) return false;
        SyncMotionToUi();
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_remove_skin", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        std::uint32_t si = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("skinIndex", 0)));
        const std::string byName = payload.GetExtraString("name", payload.textPayload);
        if (!byName.empty()) {
            const auto* a2 = motionEditor_.GetAnim2DAsset();
            if (!a2) return false;
            bool found = false;
            for (std::uint32_t idx = 0u; idx < a2->skins.size(); ++idx) {
                if (a2->skins[idx].name == byName) {
                    si = idx;
                    found = true;
                    break;
                }
            }
            if (!found) return false;
        }
        if (!motionEditor_.RemoveSkinAnim2D(si)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_equip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        aero_engine::anim2d::Anim2DEquipDef eq{};
        eq.mountName = payload.GetExtraString("mount", "WeaponSocket");
        eq.assetPath = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("asset", "");
        eq.sliceName = payload.GetExtraString("slice", "");
        eq.sortingOrderOffset = static_cast<std::int32_t>(payload.GetExtraInt("sortingOrder", 1));
        eq.visible = payload.GetExtraBool("visible", true);
        if (!motionEditor_.AddOrPatchEquipAnim2D(MOTION_EDITOR_INVALID_INDEX, eq)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_equip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t eqi = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("equipIndex", 0)));
        if (!motionEditor_.RemoveEquipAnim2D(eqi)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_dir_override", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::uint32_t vtIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIndex", std::max(0, anim2dSelectedVisualTrackIdx_))));
        const std::int32_t dirIdx = static_cast<std::int32_t>(payload.GetExtraInt("dirIndex", static_cast<std::int64_t>(motionEditor_.Anim2dCurrentDirSlot(ci))));
        const std::int32_t frameIdx = static_cast<std::int32_t>(payload.GetExtraInt("frameIndex", std::max(0, anim2dSelectedVisualFrameIdx_)));
        if (!motionEditor_.RemoveVisualDirOverrideAnim2D(ci, vtIdx, dirIdx, frameIdx)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_mount_dir_key", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t ci = motionEditor_.ActiveClipIndex();
        const std::uint32_t mi = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("mountIndex", std::max(0, anim2dSelectedMountIdx_))));
        const std::int32_t dirIdx = static_cast<std::int32_t>(payload.GetExtraInt("dirIndex", static_cast<std::int64_t>(motionEditor_.Anim2dCurrentDirSlot(ci))));
        if (!motionEditor_.RemoveMountDirKeyAnim2D(ci, mi, dirIdx)) return false;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_subsm", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "CombatSubSM");
        const std::string entryChild = payload.GetExtraString("entryChild", name + "_Entry");
        const std::string clipName = payload.GetExtraString("clip", "");
        const float ex = static_cast<float>(payload.GetExtraDouble("x", 300.0));
        const float ey = static_cast<float>(payload.GetExtraDouble("y", 220.0));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddSubStateMachineAnim2D(li, name, entryChild, clipName, ex, ey, &outIdx)) return false;
        (void)motionEditor_.SelectLayer(li);
        (void)motionEditor_.SelectState(outIdx);
        motionStageMode_ = MotionStageMode::StateMachine;
        inspectorShowingMotionState_ = true;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_blendspace1d", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Locomotion1D");
        const std::string px = payload.GetExtraString("paramX", "Speed");
        const float ex = static_cast<float>(payload.GetExtraDouble("x", 280.0));
        const float ey = static_cast<float>(payload.GetExtraDouble("y", 160.0));
        std::uint32_t outIdx = 0u;
        if (!motionEditor_.AddBlendSpace1DAnim2D(li, name, px, ex, ey, &outIdx)) return false;
        (void)motionEditor_.SelectLayer(li);
        (void)motionEditor_.SelectState(outIdx);
        motionStageMode_ = MotionStageMode::StateMachine;
        inspectorShowingMotionState_ = true;
        SyncMotionToUi();
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_patch_transition_v4", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::int64_t defTi = (anim2dSelectedTransitionIdx_ >= 0) ? anim2dSelectedTransitionIdx_ : 0;
        const std::uint32_t ti = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("transitionIndex", defTi)));
        const float fade = static_cast<float>(payload.GetExtraDouble("fadeSec", 0.08));
        const std::int32_t prio = static_cast<std::int32_t>(payload.GetExtraInt("priority", 0));
        const auto intr = static_cast<aero_engine::anim2d::Anim2DInterruptSource>(
            std::clamp<std::int64_t>(payload.GetExtraInt("interruptSource", 0), 0, 3));
        const bool hasExit = payload.GetExtraBool("hasExitTime", false);
        const float exitNorm = static_cast<float>(payload.GetExtraDouble("exitTime", 0.9));
        if (!motionEditor_.PatchTransitionV4Anim2D(li, ti, fade, prio, intr, hasExit, exitNorm)) return false;
        SyncAnim2dPanels(Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_window_cond", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::int64_t defTi = (anim2dSelectedTransitionIdx_ >= 0) ? anim2dSelectedTransitionIdx_ : 0;
        const std::uint32_t ti = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("transitionIndex", defTi)));
        const auto wKind = aero_engine::anim2d::WindowKindFromString(payload.GetExtraString("windowKind", "Cancel"));
        const std::string tag = payload.GetExtraString("tag", "");
        if (!motionEditor_.AddWindowConditionAnim2D(li, ti, wKind, tag)) return false;
        SyncAnim2dPanels(Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_add_layer", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string name = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name", "Overlay");
        const auto blendMode = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("blendMode", 0), 0, 1));
        const float weight = std::clamp(static_cast<float>(payload.GetExtraDouble("weight", 1.0)), 0.0f, 1.0f);
        const bool enabled = payload.GetExtraBool("enabled", true);
        std::vector<std::string> mask;
        const std::string maskCsv = payload.GetExtraString("trackMask", "");
        if (!maskCsv.empty()) {
            std::size_t p = 0u;
            while (p <= maskCsv.size()) {
                const std::size_t c = maskCsv.find(',', p);
                std::string tok = (c == std::string::npos) ? maskCsv.substr(p) : maskCsv.substr(p, c - p);
                while (!tok.empty() && tok.front() == ' ') tok.erase(tok.begin());
                while (!tok.empty() && tok.back() == ' ') tok.pop_back();
                if (!tok.empty()) mask.push_back(std::move(tok));
                if (c == std::string::npos) break;
                p = c + 1u;
            }
        }
        std::uint32_t outLi = 0u;
        if (!motionEditor_.AddLayerAnim2D(name, blendMode, weight, enabled, mask, &outLi)) return false;
        (void)motionEditor_.SelectLayer(outLi);
        SyncAnim2dPanels(Anim2DSyncMask::Navigator | Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector | Anim2DSyncMask::Stage);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_remove_layer", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        if (!motionEditor_.RemoveLayerAnim2D(li)) return false;
        SyncAnim2dPanels(Anim2DSyncMask::Navigator | Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector | Anim2DSyncMask::Stage);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_set_layer_track_mask", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const std::string maskCsv = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("trackMask", "");
        std::vector<std::string> mask;
        if (!maskCsv.empty()) {
            std::size_t p = 0u;
            while (p <= maskCsv.size()) {
                const std::size_t c = maskCsv.find(',', p);
                std::string tok = (c == std::string::npos) ? maskCsv.substr(p) : maskCsv.substr(p, c - p);
                while (!tok.empty() && tok.front() == ' ') tok.erase(tok.begin());
                while (!tok.empty() && tok.back() == ' ') tok.pop_back();
                if (!tok.empty()) mask.push_back(std::move(tok));
                if (c == std::string::npos) break;
                p = c + 1u;
            }
        }
        if (!motionEditor_.SetLayerTrackMaskAnim2D(li, mask)) return false;
        SyncAnim2dPanels(Anim2DSyncMask::Navigator | Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector | Anim2DSyncMask::Stage);
        SyncUndoHistoryToUi();
        return true;
    });
    reg("anim2d_enter_subsm", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::string subName = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name", "");
        motionEditor_.SetAnim2dActiveSubSm(subName);
        motionStageMode_ = MotionStageMode::StateMachine;
        SyncAnim2dPanels(Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector);
        return true;
    });
    reg("anim2d_exit_subsm", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        motionEditor_.SetAnim2dActiveSubSm({});
        SyncAnim2dPanels(Anim2DSyncMask::StateMachine | Anim2DSyncMask::Inspector);
        return true;
    });
    reg("anim2d_set_onion_skin_config", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        auto cfg = motionEditor_.GetAnim2dOnionSkinConfig();
        if (payload.extras.count("enabled")) {
            cfg.enabled = payload.GetExtraBool("enabled", cfg.enabled);
            motionOnionSkinEnabled_ = cfg.enabled;
        }
        if (payload.extras.count("prevFrames")) cfg.prevFrames = static_cast<int>(std::clamp<std::int64_t>(payload.GetExtraInt("prevFrames", cfg.prevFrames), 0, 5));
        if (payload.extras.count("nextFrames")) cfg.nextFrames = static_cast<int>(std::clamp<std::int64_t>(payload.GetExtraInt("nextFrames", cfg.nextFrames), 0, 5));
        if (payload.extras.count("opacity")) cfg.baseOpacity = std::clamp(static_cast<float>(payload.GetExtraDouble("opacity", cfg.baseOpacity)), 0.05f, 0.85f);
        if (payload.extras.count("wrapLoop")) cfg.wrapLoop = payload.GetExtraBool("wrapLoop", cfg.wrapLoop);
        if (payload.extras.count("drawInFront")) cfg.drawInFront = payload.GetExtraBool("drawInFront", cfg.drawInFront);
        motionEditor_.SetAnim2dOnionSkinConfig(cfg);
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_set_stage_guides", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        auto cfg = motionEditor_.GetAnim2dStageGuides();
        if (payload.extras.count("checkerboard")) cfg.showCheckerboard = payload.GetExtraBool("checkerboard", cfg.showCheckerboard);
        if (payload.extras.count("pixelGrid")) cfg.showPixelGrid = payload.GetExtraBool("pixelGrid", cfg.showPixelGrid);
        if (payload.extras.count("groundLine")) cfg.showGroundLine = payload.GetExtraBool("groundLine", cfg.showGroundLine);
        if (payload.extras.count("pivotCrosshair")) cfg.showPivotCrosshair = payload.GetExtraBool("pivotCrosshair", cfg.showPivotCrosshair);
        if (payload.extras.count("rootMotionTrail")) cfg.showRootMotionTrail = payload.GetExtraBool("rootMotionTrail", cfg.showRootMotionTrail);
        if (payload.extras.count("gpuPreview")) cfg.useGpuPreviewHost = payload.GetExtraBool("gpuPreview", cfg.useGpuPreviewHost);
        if (payload.extras.count("useGpuPreviewHost")) cfg.useGpuPreviewHost = payload.GetExtraBool("useGpuPreviewHost", cfg.useGpuPreviewHost);
        if (payload.extras.count("previewLighting")) cfg.previewLighting = payload.GetExtraBool("previewLighting", cfg.previewLighting);
        motionEditor_.SetAnim2dStageGuides(cfg);
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_set_layer_weight", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::uint32_t li = static_cast<std::uint32_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("layerIndex", static_cast<std::int64_t>(motionEditor_.ActiveLayerIndex()))));
        const float w = static_cast<float>(payload.GetExtraDouble("weight", payload.floatVal));
        if (!motionEditor_.SetRuntimeLayerWeightAnim2D(li, w)) return false;
        (void)RenderMotionViewportAndPublishTexture();
        return true;
    });
    reg("anim2d_set_work_area", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const bool en = payload.GetExtraBool("enabled", !motionEditor_.GetAnim2dWorkArea().enabled);
        const float s = static_cast<float>(payload.GetExtraDouble("startSec", 0.0));
        const float e = static_cast<float>(payload.GetExtraDouble("endSec", 0.0));
        motionEditor_.SetAnim2dWorkArea(en, s, e);
        SyncMotionTimelineToUi();
        return true;
    });
    reg("anim2d_play_audio_preview", [this](const EditorCommandPayload& payload) {
        if (payload.GetExtraBool("stop", false)) {
#if defined(_WIN32)
            (void)PlaySoundW(nullptr, nullptr, 0);
#endif
            return true;
        }
        std::string relPath = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("path", "");
        if (relPath.empty() && motionEditor_.IsLoaded() && motionEditor_.IsAnim2d()) {
            const auto* a2 = motionEditor_.GetAnim2DAsset();
            const std::uint32_t ci = motionEditor_.ActiveClipIndex();
            const std::int32_t ai = static_cast<std::int32_t>(payload.GetExtraInt("audioIndex", anim2dSelectedAudioIdx_));
            if (a2 && ci < a2->clips.size() && ai >= 0 && static_cast<std::size_t>(ai) < a2->clips[ci].audios.size()) {
                relPath = a2->clips[ci].audios[static_cast<std::size_t>(ai)].audioPath;
            }
        }
        if (relPath.empty()) return false;
        std::filesystem::path absWav = U8Path(relPath);
        if (!absWav.is_absolute() && !assetDb_.ProjectRoot().empty()) {
            absWav = (assetDb_.ProjectRoot() / absWav).lexically_normal();
        }
        std::error_code ec;
        if (!std::filesystem::is_regular_file(absWav, ec)) return false;
#if defined(_WIN32)
        (void)PlaySoundW(absWav.wstring().c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
        return true;
#else
        return false;
#endif
    });
    auto defaultAnim2dSlotIsSliced = [this]() {
        const auto* asset = motionEditor_.GetAnim2DAsset();
        if (!asset) return false;
        const std::string_view defaultSlot = asset->defaultSlot.empty() ? std::string_view{"body"} : std::string_view{asset->defaultSlot};
        for (const auto& slot : asset->slots) {
            if (slot.name != defaultSlot || slot.baseColorPath.empty()) continue;
            const auto* atlas = LoadCachedViewportTexture(slot.baseColorPath);
            return atlas && atlas->img.Valid() && !atlas->imp.slices.empty();
        }
        return false;
    };
    reg("motion_add_clip", [this, defaultAnim2dSlotIsSliced](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const auto clips = motionEditor_.GetClips();
        std::string name = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name", "Clip_" + std::to_string(clips.size() + 1u));
        const float dur = std::max(0.1f, static_cast<float>(payload.GetExtraDouble("duration", payload.floatVal > 0.0f ? payload.floatVal : 1.0f)));
        const auto loopMode = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("loopMode", 1), 0, 2));
        std::uint32_t newClipIdx = 0u;
        const bool ok = motionEditor_.AddClip(name, dur, loopMode, &newClipIdx, defaultAnim2dSlotIsSliced());
        if (ok) {
            (void)motionEditor_.SelectClip(newClipIdx);
            if (motionEditor_.IsAnim2d()) {
                motionStageMode_ = MotionStageMode::Animate;
                anim2dCanvasKind_ = "clip";
                anim2dSelectedFocusKind_ = "clip";
                inspectorShowingMotionState_ = false;
            }
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_remove_clip", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t cIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const bool ok = motionEditor_.RemoveClip(cIdx);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_set_clip_group", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t cIdx = payload.extras.count("clipIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)))
            : motionEditor_.ActiveClipIndex();
        const std::string grp = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("groupName");
        const float fps = static_cast<float>(payload.GetExtraDouble("fps", payload.floatVal > 0.5f ? payload.floatVal : 0.0));
        const bool ok = motionEditor_.SetClipGroupAndFps(cIdx, grp, fps);
        if (ok) {
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
        }
        return ok;
    });
    reg("motion_import_atlas_slices", [this](const EditorCommandPayload& payload) {
        std::string texRel = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("texturePath");
        std::vector<SpriteSliceRect> slices;
        if (texRel.empty() && activeTextureLoaded_ && !inspectedAssetPath_.empty()) {
            texRel = inspectedAssetPath_;
            slices = activeTextureImport_.slices;
        }
        if (slices.empty() && !texRel.empty()) {
            std::filesystem::path absTex = U8Path(texRel);
            if (!absTex.is_absolute() && !assetDb_.ProjectRoot().empty()) {
                absTex = assetDb_.ProjectRoot() / absTex;
            }
            TextureImportSettings imp{};
            const std::filesystem::path impPath = U8Path(ToUtf8GenericStr(absTex) + ".import");
            if (SpriteSheetSlicer::LoadTextureImportSidecar(impPath, imp, nullptr)) {
                slices = std::move(imp.slices);
            }
            if (!assetDb_.ProjectRoot().empty()) {
                std::error_code ec;
                const auto rel = std::filesystem::relative(absTex, assetDb_.ProjectRoot(), ec);
                if (!ec) texRel = ToUtf8GenericStr(rel);
            }
        }
        if (slices.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Motion", "No sprite slices found in texture .import to build frame clip");
            return false;
        }
        const std::string prefix = payload.GetExtraString("prefix");
        const std::string slicesCsv = payload.GetExtraString("slicesCsv");
        std::vector<std::string> selectedNames;
        if (!slicesCsv.empty()) {
            std::size_t pos = 0u;
            while (pos <= slicesCsv.size()) {
                const std::size_t sep = slicesCsv.find_first_of("|,", pos);
                const std::string part = (sep == std::string::npos) ? slicesCsv.substr(pos) : slicesCsv.substr(pos, sep - pos);
                if (!part.empty()) selectedNames.push_back(part);
                if (sep == std::string::npos) break;
                pos = sep + 1u;
            }
        } else {
            for (const auto& s : slices) {
                if (prefix.empty() || s.name.rfind(prefix, 0) == 0) {
                    selectedNames.push_back(s.name);
                }
            }
            if (selectedNames.empty() && !prefix.empty()) {
                std::string lowPref = prefix;
                for (char& ch : lowPref) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                for (const auto& s : slices) {
                    std::string lowName = s.name;
                    for (char& ch : lowName) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    if (lowName.find(lowPref) != std::string::npos) {
                        selectedNames.push_back(s.name);
                    }
                }
            }
        }
        if (selectedNames.empty()) return false;

        if (!motionEditor_.IsLoaded() || payload.GetExtraBool("createNew", false)) {
            const std::string baseName = std::filesystem::path(texRel).stem().string();
            std::filesystem::path createdPath;
            const std::string fmt = payload.GetExtraString("format", "anim2d");
            if (fmt == "amob") {
                if (!CreateNewMotionAsset("animations", baseName.empty() ? "SpriteMotion" : baseName, 256.0f, 256.0f, true, &createdPath)) {
                    return false;
                }
            } else {
                const float fpsInit = static_cast<float>(payload.GetExtraDouble("fps", 12.0));
                if (!CreateNewAnim2dAsset("anims", baseName.empty() ? "SpriteActor2D" : baseName, 100.0f, fpsInit, true, &createdPath)) {
                    return false;
                }
            }
        }
        const std::string slotName = payload.GetExtraString("slotName", motionEditor_.IsAnim2d() ? "body" : "BodySprite");
        const std::string clipName = payload.GetExtraString("clipName", prefix.empty() ? "SpriteAction" : prefix);
        const std::string groupName = payload.GetExtraString("groupName", "SpriteActions");
        const float fps = static_cast<float>(payload.GetExtraDouble("fps", 12.0));
        const std::uint32_t holdFrames = static_cast<std::uint32_t>(std::max<std::int64_t>(1, payload.GetExtraInt("holdFrames", 1)));
        const bool loop = payload.GetExtraBool("loop", true);

        std::uint32_t outIdx = 0u;
        bool ok = false;
        if (motionEditor_.IsAnim2d()) {
            const std::string nrm = payload.GetExtraString("normalPath");
            const std::string ems = payload.GetExtraString("emissivePath");
            const std::int32_t dmOverride = static_cast<std::int32_t>(payload.GetExtraInt("dirMode", -1));
            ok = motionEditor_.AutoGroupSlicesToClipsAnim2D(slotName, texRel, nrm, ems, selectedNames, dmOverride, fps, &outIdx);
        } else {
            ok = motionEditor_.AppendSpriteFramesToClip(
                slotName, clipName, groupName, texRel, selectedNames, fps, holdFrames, loop, &outIdx);
        }
        if (ok) {
            if (payload.GetExtraBool("addState", false)) {
                if (motionEditor_.GetSummary().stateMachineCount == 0u) {
                    (void)motionEditor_.AddStateMachine("MainSM", nullptr);
                }
                const std::uint32_t lIdx = motionEditor_.ActiveLayerIndex();
                const auto existingStates = motionEditor_.GetLayerStates(lIdx);
                std::uint32_t existingSt = MOTION_EDITOR_INVALID_INDEX;
                for (const auto& st : existingStates) {
                    if (st.name == clipName || st.clipIndex == outIdx) {
                        existingSt = st.localIndex;
                        break;
                    }
                }
                if (existingSt == MOTION_EDITOR_INVALID_INDEX) {
                    (void)motionEditor_.AddState(lIdx, clipName, outIdx, 3u, &existingSt);
                }
                if (existingSt != MOTION_EDITOR_INVALID_INDEX) {
                    (void)motionEditor_.SelectState(existingSt);
                    inspectorShowingMotionState_ = true;
                }
            }
            motionScrubForceSeek_ = true;
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncMotionPlaybackTickToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Motion",
                "Imported " + std::to_string(selectedNames.size()) + " sprite frames into '" + groupName + "/" + clipName + "'");
        }
        return ok;
    });
    reg("motion_add_sm_state", [this, defaultAnim2dSlotIsSliced](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        if (motionEditor_.GetSummary().stateMachineCount == 0u) {
            (void)motionEditor_.AddStateMachine("MainSM", nullptr);
        }
        const std::uint32_t layerIdx = motionEditor_.ActiveLayerIndex();
        const auto states = motionEditor_.GetLayerStates(layerIdx);
        std::string stName = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("name", "State_" + std::to_string(states.size() + 1u));
        std::uint32_t clipIdx = MOTION_EDITOR_INVALID_INDEX;
        if (payload.extras.count("clipIndex")) {
            clipIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("clipIndex", 0)));
        } else if (payload.GetExtraBool("createClip", false)) {
            const float dur = std::max(0.1f, static_cast<float>(payload.GetExtraDouble("duration", 1.0)));
            (void)motionEditor_.AddClip(stName, dur, 1u, &clipIdx, defaultAnim2dSlotIsSliced());
        } else {
            const auto clips = motionEditor_.GetClips();
            clipIdx = !clips.empty() ? motionEditor_.ActiveClipIndex() : MOTION_EDITOR_INVALID_INDEX;
        }
        std::uint32_t newStIdx = 0u;
        const bool ok = motionEditor_.AddState(layerIdx, stName, clipIdx, 3u, &newStIdx);
        if (ok) {
            motionScrubForceSeek_ = true;
            (void)motionEditor_.SelectState(newStIdx);
            inspectorShowingMotionState_ = true;
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncMotionPlaybackTickToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_remove_sm_state", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t layerIdx = motionEditor_.ActiveLayerIndex();
        const std::uint32_t stIdx = payload.extras.count("stateIndex")
            ? static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("stateIndex", 0)))
            : motionEditor_.SelectedStateIndex();
        if (stIdx == MOTION_EDITOR_INVALID_INDEX) return false;
        const bool ok = motionEditor_.RemoveState(layerIdx, stIdx);
        if (ok) {
            inspectorShowingMotionState_ = false;
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_input", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::string name = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("name", "Param");
        const std::int64_t maxKind = motionEditor_.IsAnim2d() ? 3 : 2;
        const std::uint8_t kind = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("kind", 0), 0, maxKind));
        const float defVal = static_cast<float>(payload.GetExtraDouble("defaultValue", payload.floatVal));
        const bool ok = motionEditor_.AddInput(name, kind, defVal, nullptr);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_open_host_binding_editor", [this](const EditorCommandPayload&) {
        if (!motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        SyncMotionStructureEditorsToUi(1, MOTION_EDITOR_INVALID_INDEX);
        return true;
    });
    auto onMotionHostBindingChanged = [this]() {
        transactionBus_.BreakCoalesceChain();
        SyncMotionToUi();
        SyncMotionStructureEditorsToUi(1, MOTION_EDITOR_INVALID_INDEX, false);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
    };
    reg("motion_set_host_binding", [this, onMotionHostBindingChanged](const EditorCommandPayload& payload) {
        const auto input = payload.GetExtraInt("inputIndex", -1);
        const auto name = payload.GetExtraString("name", payload.textPayload);
        const bool ok = input >= 0 && input <= 65535 &&
            motionEditor_.SetHostBinding(name, static_cast<std::uint32_t>(input));
        if (ok) onMotionHostBindingChanged();
        return ok;
    });
    reg("motion_remove_host_binding", [this, onMotionHostBindingChanged](const EditorCommandPayload& payload) {
        const bool ok = motionEditor_.RemoveHostBinding(payload.GetExtraString("name", payload.textPayload));
        if (ok) onMotionHostBindingChanged();
        return ok;
    });
    reg("motion_remove_input", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t inIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("inputIndex", 0)));
        const bool ok = motionEditor_.RemoveInput(inIdx);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_add_condition", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        std::uint32_t trIdx = MOTION_EDITOR_INVALID_INDEX;
        if (payload.extras.count("transitionGlobalIndex")) {
            trIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("transitionGlobalIndex", 0)));
        } else {
            const auto allTr = motionEditor_.GetLayerTransitions(motionEditor_.ActiveLayerIndex());
            const std::uint32_t selSt = motionEditor_.SelectedStateIndex();
            for (const auto& t : allTr) {
                if (selSt != MOTION_EDITOR_INVALID_INDEX && t.fromStateIndex == selSt) {
                    trIdx = t.globalIndex;
                    break;
                }
            }
            if (trIdx == MOTION_EDITOR_INVALID_INDEX && !allTr.empty()) {
                trIdx = allTr.front().globalIndex;
            }
        }
        if (trIdx == MOTION_EDITOR_INVALID_INDEX) return false;
        const std::uint32_t inIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("inputIndex", 0)));
        const std::uint8_t op = static_cast<std::uint8_t>(std::clamp<std::int64_t>(payload.GetExtraInt("op", 0), 0, 6));
        const float thresh = static_cast<float>(payload.GetExtraDouble("threshold", payload.floatVal));
        const bool ok = motionEditor_.AddTransitionCondition(trIdx, inIdx, op, thresh, nullptr);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionStateMachineToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("motion_remove_condition", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::uint32_t trIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("transitionGlobalIndex", 0)));
        const std::uint32_t condLocalIdx = static_cast<std::uint32_t>(std::max<std::int64_t>(0, payload.GetExtraInt("condLocalIndex", 0)));
        const bool ok = motionEditor_.RemoveTransitionCondition(trIdx, condLocalIdx);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncMotionStateMachineToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });

    auto seqSelectKeysHandler = [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        if (payload.GetExtraBool("clear", false) && payload.GetExtraString("keys").empty()) {
            selectedSequencerKeys_.clear();
        } else {
            selectedSequencerKeys_ = parseKeyframeRefs(payload);
        }
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            if (!selectedSequencerKeys_.empty()) {
                (void)motionEditor_.SelectLocalTrack(static_cast<std::uint32_t>(selectedSequencerKeys_.front().trackIdx));
                if (motionEditor_.IsAnim2d()) {
                    const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
                    const auto& selRef = selectedSequencerKeys_.front();
                    if (selRef.trackIdx < tracks.size()) {
                        const auto keys = motionEditor_.GetTrackKeyframes(tracks[selRef.trackIdx].globalIndex);
                        if (selRef.keyIdx < keys.size()) {
                            motionScrubForceSeek_ = true;
                            (void)motionEditor_.ScrubActiveClip(keys[selRef.keyIdx].timeSec, nullptr);
                            SyncMotionPlaybackTickToUi();
                            SyncInspectorToUi();
                            (void)RenderMotionViewportAndPublishTexture();
                        }
                    }
                }
            }
            SyncMotionTimelineToUi();
        } else {
            if (!selectedSequencerKeys_.empty() &&
                selectedSequencerKeys_.front().trackIdx < sequencerEditor_.Clip().floatTracks.size()) {
                activeSequencerTrackIdx_ = selectedSequencerKeys_.front().trackIdx;
            }
            SyncSequencerToUi();
        }
        return true;
    };
    reg("seq_select_keys", seqSelectKeysHandler);
    reg("seq_select_key", seqSelectKeysHandler);

    auto seqDeleteKeysHandler = [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        const auto refs = parseKeyframeRefs(payload);
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            if (motionEditor_.IsAnim2d() && anim2dSelectedKeyframeIdx_ >= 0) {
                const std::uint32_t ci = motionEditor_.ActiveClipIndex();
                const std::string selKind = (anim2dSelectedFocusKind_ == "mount")
                    ? "mount"
                    : (anim2dSelectedFocusKind_ == "audio" ? "audio" : "visual");
                const std::uint32_t selIdx = static_cast<std::uint32_t>(std::max(0,
                    selKind == "mount" ? anim2dSelectedMountIdx_
                        : (selKind == "audio" ? anim2dSelectedAudioIdx_ : anim2dSelectedVisualTrackIdx_)));
                if (motionEditor_.RemoveTrackKeyframeAnim2D(ci, selKind, selIdx, static_cast<std::uint32_t>(anim2dSelectedKeyframeIdx_))) {
                    anim2dSelectedKeyframeIdx_ = -1;
                    (void)motionEditor_.ScrubActiveClip(motionEditor_.CurrentTime(), nullptr);
                    transactionBus_.BreakCoalesceChain();
                    SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
            if (refs.empty()) return false;
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            // Delete in descending local key index order so indices don't shift mid-loop
            std::vector<KeyframeRef> sorted = refs;
            std::sort(sorted.begin(), sorted.end(), [](const KeyframeRef& a, const KeyframeRef& b) {
                return (a.trackIdx != b.trackIdx) ? (a.trackIdx > b.trackIdx) : (a.keyIdx > b.keyIdx);
            });
            bool anyOk = false;
            for (const auto& r : sorted) {
                if (r.trackIdx >= tracks.size()) continue;
                if (motionEditor_.RemoveKeyframe(tracks[r.trackIdx].globalIndex, static_cast<std::uint32_t>(r.keyIdx))) {
                    anyOk = true;
                }
            }
            if (anyOk) {
                selectedSequencerKeys_.clear();
                if (motionEditor_.IsAnim2d()) {
                    (void)motionEditor_.ScrubActiveClip(motionEditor_.CurrentTime(), nullptr);
                }
                transactionBus_.BreakCoalesceChain();
                SyncMotionToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
            return anyOk;
        }
        const bool ok = sequencerEditor_.DeleteFloatKeys(refs);
        if (ok) {
            selectedSequencerKeys_.clear();
            transactionBus_.BreakCoalesceChain();
            SyncSequencerToUi();
            SyncInspectorToUi();
            RenderSceneViewportAndPublishTexture();
            RenderGameViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    };
    reg("seq_delete_keys", seqDeleteKeysHandler);
    reg("seq_delete_key", seqDeleteKeysHandler);

    reg("seq_move_keys", [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        const double dt = payload.GetExtraDouble("dt", static_cast<double>(payload.pointerX));
        const float dv = static_cast<float>(payload.GetExtraDouble("dv", static_cast<double>(payload.pointerY)));
        const int phase = payload.extras.count("editPhase")
            ? static_cast<int>(payload.GetExtraInt("editPhase", -1))
            : payload.editPhase;
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            auto collectRefs = [&]() {
                motionDragStartKeys_.clear();
                motionDragKeyGlobalIndices_.clear();
                const auto refs = parseKeyframeRefs(payload);
                for (const auto& r : refs) {
                    if (r.trackIdx >= tracks.size()) continue;
                    const auto keys = motionEditor_.GetTrackKeyframes(tracks[r.trackIdx].globalIndex);
                    if (r.keyIdx >= keys.size()) continue;
                    motion_editor_keyframe_t raw{};
                    if (MotionEditor_GetKeyframeInfo(motionEditor_.SessionHandle(), keys[r.keyIdx].globalIndex, &raw) == MOTION_EDITOR_OK) {
                        motionDragStartKeys_.push_back(raw);
                        motionDragKeyGlobalIndices_.push_back(keys[r.keyIdx].globalIndex);
                    }
                }
            };
            bool ok = false;
            bool committed = false;
            if (phase == 0 && !payload.GetExtraBool("oneshot", false)) {
                collectRefs();
                ok = !motionDragKeyGlobalIndices_.empty() && motionEditor_.BeginLiveDrag();
            } else if (phase == 1) {
                if (!motionEditor_.IsLiveDragActive()) {
                    collectRefs();
                    (void)motionEditor_.BeginLiveDrag();
                }
                for (std::size_t i = 0u; i < motionDragKeyGlobalIndices_.size(); ++i) {
                    motion_editor_keyframe_t kf = motionDragStartKeys_[i];
                    kf.time_sec = std::max(0.0f, kf.time_sec + static_cast<float>(dt));
                    kf.scalar_value = kf.scalar_value + dv;
                    if (motionEditor_.PatchKeyframeLive(motionDragKeyGlobalIndices_[i], kf)) ok = true;
                }
            } else if (phase == 2 && motionEditor_.IsLiveDragActive()) {
                if (std::fabs(dt) > 1e-6 || std::fabs(dv) > 1e-6) {
                    for (std::size_t i = 0u; i < motionDragKeyGlobalIndices_.size(); ++i) {
                        motion_editor_keyframe_t kf = motionDragStartKeys_[i];
                        kf.time_sec = std::max(0.0f, kf.time_sec + static_cast<float>(dt));
                        kf.scalar_value = kf.scalar_value + dv;
                        (void)motionEditor_.PatchKeyframeLive(motionDragKeyGlobalIndices_[i], kf);
                    }
                }
                ok = motionEditor_.EndLiveDrag("Drag Motion Keyframes");
                motionDragStartKeys_.clear();
                motionDragKeyGlobalIndices_.clear();
                committed = ok;
            } else {
                collectRefs();
                const std::string mKey = payload.GetExtraString("mergeKey");
                for (std::size_t i = 0u; i < motionDragKeyGlobalIndices_.size(); ++i) {
                    motion_editor_keyframe_t kf = motionDragStartKeys_[i];
                    kf.time_sec = std::max(0.0f, kf.time_sec + static_cast<float>(dt));
                    kf.scalar_value = kf.scalar_value + dv;
                    if (motionEditor_.PatchKeyframe(motionDragKeyGlobalIndices_[i], kf, mKey)) ok = true;
                }
                motionDragStartKeys_.clear();
                motionDragKeyGlobalIndices_.clear();
                committed = ok && mKey.empty();
            }
            if (ok) {
                (void)motionEditor_.ScrubActiveClip(motionEditor_.CurrentTime(), nullptr);
                SyncMotionToUi();
                if (committed) {
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                }
            }
            return ok;
        }
        bool ok = false;
        bool committed = false;
        if (phase == 0 && !payload.GetExtraBool("oneshot", false)) {
            dragStartSequencerKeys_ = selectedSequencerKeys_;
            const auto refs = parseKeyframeRefs(payload);
            ok = sequencerEditor_.BeginKeyDrag(refs);
        } else if (phase == 1) {
            if (!sequencerEditor_.IsKeyDragActive()) {
                dragStartSequencerKeys_ = selectedSequencerKeys_;
                (void)sequencerEditor_.BeginKeyDrag(parseKeyframeRefs(payload));
            }
            ok = sequencerEditor_.UpdateKeyDrag(dt, dv);
            if (ok) {
                selectedSequencerKeys_ = !dragStartSequencerKeys_.empty()
                    ? sequencerEditor_.RemapFromDragStart(dragStartSequencerKeys_)
                    : sequencerEditor_.RemappedDragKeys();
            }
        } else if (phase == 2 && sequencerEditor_.IsKeyDragActive()) {
            if (std::fabs(dt) > 1e-6 || std::fabs(dv) > 1e-6) {
                (void)sequencerEditor_.UpdateKeyDrag(dt, dv);
            }
            ok = sequencerEditor_.EndKeyDrag();
            if (ok) {
                selectedSequencerKeys_ = !dragStartSequencerKeys_.empty()
                    ? sequencerEditor_.RemapFromDragStart(dragStartSequencerKeys_)
                    : sequencerEditor_.RemappedDragKeys();
            }
            dragStartSequencerKeys_.clear();
            committed = ok;
        } else {
            const auto refs = parseKeyframeRefs(payload);
            const std::string mergeKey = payload.GetExtraString("mergeKey");
            ok = sequencerEditor_.MoveFloatKeys(refs, dt, dv, mergeKey);
            if (ok && !selectedSequencerKeys_.empty()) {
                selectedSequencerKeys_ = sequencerEditor_.RemapFromDragStart(selectedSequencerKeys_);
            }
            committed = ok && mergeKey.empty();
        }
        if (ok) {
            sequencerEditor_.Seek(
                sequencerEditor_.CurrentTime(),
                [this](std::uint64_t eid, std::string_view path, float val) {
                    ApplyTimelinePreviewSample(eid, path, val);
                });
            SyncSequencerToUi();
            RenderSceneViewportAndPublishTexture();
            RenderGameViewportAndPublishTexture();
            if (committed) {
                SyncInspectorToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
        }
        return ok;
    });

    struct MotionCopiedKeyEntry {
        std::size_t localTrackIdx = 0u;
        float relTimeSec = 0.0f;
        motion_editor_keyframe_t kf{};
    };
    auto sharedMotionClipboard = std::make_shared<std::vector<MotionCopiedKeyEntry>>();

    reg("seq_copy_keys", [this, parseKeyframeRefs, sharedMotionClipboard](const EditorCommandPayload& payload) {
        const auto refs = parseKeyframeRefs(payload);
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            if (motionEditor_.IsAnim2d()) {
                const auto* a2 = motionEditor_.GetAnim2DAsset();
                const std::uint32_t ci = motionEditor_.ActiveClipIndex();
                if (!a2 || ci >= a2->clips.size()) return false;
                const auto& clip = a2->clips[ci];
                anim2dKeyClipboard_.clear();
                float minT = 1e9f;
                const std::string selKind = (anim2dSelectedFocusKind_ == "mount")
                    ? "mount"
                    : (anim2dSelectedFocusKind_ == "audio" ? "audio" : "visual");
                const std::uint32_t selIdx = static_cast<std::uint32_t>(std::max(0,
                    selKind == "mount" ? anim2dSelectedMountIdx_
                        : (selKind == "audio" ? anim2dSelectedAudioIdx_ : anim2dSelectedVisualTrackIdx_)));
                const std::vector<aero_engine::anim2d::Anim2DTrackKeyframe>* kfs = nullptr;
                if (selKind == "visual" && selIdx < clip.visualTracks.size()) kfs = &clip.visualTracks[selIdx].keyframes;
                else if (selKind == "mount" && selIdx < clip.mounts.size()) kfs = &clip.mounts[selIdx].keyframes;
                else if (selKind == "audio" && selIdx < clip.audios.size()) kfs = &clip.audios[selIdx].keyframes;
                if (kfs && anim2dSelectedKeyframeIdx_ >= 0 &&
                    static_cast<std::size_t>(anim2dSelectedKeyframeIdx_) < kfs->size()) {
                    const auto& kf = (*kfs)[static_cast<std::size_t>(anim2dSelectedKeyframeIdx_)];
                    minT = std::min(minT, kf.timeSec);
                    anim2dKeyClipboard_.push_back(Anim2dCopiedTrackKey{selKind, selIdx, kf.timeSec, kf});
                }
                for (auto& item : anim2dKeyClipboard_) {
                    item.relTimeSec = std::max(0.0f, item.relTimeSec - minT);
                }
                return !anim2dKeyClipboard_.empty();
            }
            if (refs.empty()) return false;
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            sharedMotionClipboard->clear();
            float minT = 1e9f;
            for (const auto& r : refs) {
                if (r.trackIdx >= tracks.size()) continue;
                const auto keys = motionEditor_.GetTrackKeyframes(tracks[r.trackIdx].globalIndex);
                if (r.keyIdx >= keys.size()) continue;
                motion_editor_keyframe_t kf{};
                if (MotionEditor_GetKeyframeInfo(motionEditor_.SessionHandle(), keys[r.keyIdx].globalIndex, &kf) == MOTION_EDITOR_OK) {
                    minT = std::min(minT, kf.time_sec);
                    sharedMotionClipboard->push_back(MotionCopiedKeyEntry{r.trackIdx, kf.time_sec, kf});
                }
            }
            for (auto& e : *sharedMotionClipboard) {
                e.relTimeSec = std::max(0.0f, e.relTimeSec - minT);
            }
            return !sharedMotionClipboard->empty();
        }
        std::vector<std::pair<std::size_t, std::size_t>> pairs;
        pairs.reserve(refs.size());
        for (const auto& r : refs) pairs.emplace_back(r.trackIdx, r.keyIdx);
        return sequencerEditor_.CopyKeys(pairs) > 0u;
    });

    reg("seq_paste_keys", [this, sharedMotionClipboard](const EditorCommandPayload& payload) {
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            if (motionEditor_.IsAnim2d()) {
                if (anim2dKeyClipboard_.empty()) return false;
                const std::uint32_t ci = motionEditor_.ActiveClipIndex();
                const float baseT = payload.GetExtraBool("hasTime", false)
                    ? payload.sequencerTime
                    : motionEditor_.CurrentTime();
                bool anyPasted = false;
                for (const auto& item : anim2dKeyClipboard_) {
                    auto kf = item.kf;
                    kf.timeSec = std::max(0.0f, baseT + item.relTimeSec);
                    if (motionEditor_.UpsertTrackKeyframeAnim2D(ci, item.kind, item.trackIdx, kf.timeSec, kf, nullptr)) {
                        anyPasted = true;
                    }
                }
                if (!anyPasted) return false;
                transactionBus_.BreakCoalesceChain();
                SyncAnim2dPanels(Anim2DSyncMask::Stage | Anim2DSyncMask::Timeline | Anim2DSyncMask::Inspector);
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                return true;
            }
            if (sharedMotionClipboard->empty()) return false;
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            const float baseT = payload.GetExtraBool("hasTime", false)
                ? payload.sequencerTime
                : motionEditor_.CurrentTime();
            bool anyPasted = false;
            for (const auto& item : *sharedMotionClipboard) {
                if (item.localTrackIdx >= tracks.size()) continue;
                motion_editor_keyframe_t kf = item.kf;
                kf.time_sec = std::max(0.0f, baseT + item.relTimeSec);
                if (motionEditor_.AddKeyframe(tracks[item.localTrackIdx].globalIndex, kf, nullptr)) {
                    anyPasted = true;
                }
            }
            if (!anyPasted) return false;
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        const double targetT = payload.GetExtraBool("hasTime", false)
            ? static_cast<double>(payload.sequencerTime)
            : sequencerEditor_.CurrentTime();
        const std::size_t pasted = sequencerEditor_.PasteKeysAt(targetT);
        if (pasted == 0u) return false;
        transactionBus_.BreakCoalesceChain();
        SyncSequencerToUi();
        SyncInspectorToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("seq_set_tangent_handle", [this](const EditorCommandPayload& payload) {
        const std::size_t ti = static_cast<std::size_t>(std::max<std::int64_t>(
            0, payload.GetExtraInt("trackIdx", static_cast<std::int64_t>(activeSequencerTrackIdx_))));
        const std::size_t ki = static_cast<std::size_t>(std::max<std::int64_t>(0, payload.GetExtraInt("keyIdx", 0)));
        const bool isOut = payload.GetExtraBool("isOutHandle", true);
        const double ht = payload.GetExtraDouble("handleTime", sequencerEditor_.CurrentTime());
        const float hv = static_cast<float>(payload.GetExtraDouble("handleValue", 0.0));
        const std::string mergeKey = payload.GetExtraString("mergeKey");
        const int phase = payload.extras.count("editPhase")
            ? static_cast<int>(payload.GetExtraInt("editPhase", -1))
            : payload.editPhase;
        const bool ok = sequencerEditor_.SetKeyTangentFromHandle(ti, ki, isOut, ht, hv, mergeKey);
        if (ok) {
            if (mergeKey.empty() || phase == 2) {
                transactionBus_.BreakCoalesceChain();
                SyncUndoHistoryToUi();
            }
            SyncSequencerToUi();
            RenderSceneViewportAndPublishTexture();
            SyncStatusBarToUi();
        }
        return ok;
    });

    reg("seq_set_tangent_mode", [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        auto refs = parseKeyframeRefs(payload);
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
            if (tracks.empty()) return false;
            const std::uint32_t activeTr = std::min<std::uint32_t>(
                motionEditor_.ActiveLocalTrackIndex(), static_cast<std::uint32_t>(tracks.size() - 1u));
            if (refs.empty()) {
                refs.push_back(KeyframeRef{activeTr, 0u});
            }
            const int uiMode = static_cast<int>(
                payload.extras.count("mode")
                    ? payload.GetExtraInt("mode", 2)
                    : payload.GetExtraInt("tangentMode", 2));
            // Aligned with MotionInterpKind & KeyframeInterpMode: 0=Linear, 1=Hold, 2=CubicBezier, 4=Spring
            const std::uint8_t motionInterp = (uiMode == 0) ? 0u : (uiMode == 1 ? 1u : (uiMode == 4 ? 4u : 2u));
            bool anyOk = false;
            for (const auto& r : refs) {
                if (r.trackIdx >= tracks.size()) continue;
                const auto keys = motionEditor_.GetTrackKeyframes(tracks[r.trackIdx].globalIndex);
                if (r.keyIdx >= keys.size()) continue;
                motion_editor_keyframe_t kf{};
                if (MotionEditor_GetKeyframeInfo(motionEditor_.SessionHandle(), keys[r.keyIdx].globalIndex, &kf) != MOTION_EDITOR_OK) {
                    continue;
                }
                kf.interp_kind = motionInterp;
                if (motionInterp == 2u && kf.p0 == 0.0f && kf.p1 == 0.0f && kf.p2 == 0.0f && kf.p3 == 0.0f) {
                    kf.p0 = 0.42f; kf.p1 = 0.0f; kf.p2 = 0.58f; kf.p3 = 1.0f;
                }
                if (motionEditor_.PatchKeyframe(keys[r.keyIdx].globalIndex, kf, "Motion.TangentMode")) {
                    anyOk = true;
                }
            }
            if (anyOk) {
                transactionBus_.BreakCoalesceChain();
                SyncMotionToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
            return anyOk;
        }
        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        if (refs.empty() && activeSequencerTrackIdx_ < tracks.size() && !tracks[activeSequencerTrackIdx_].keys.empty()) {
            refs.push_back(KeyframeRef{activeSequencerTrackIdx_, 0u});
        }
        const int modeInt = std::clamp(
            static_cast<int>(payload.extras.count("mode")
                ? payload.GetExtraInt("mode", static_cast<std::int64_t>(KeyframeInterpMode::CubicBezier))
                : payload.GetExtraInt("tangentMode", static_cast<std::int64_t>(KeyframeInterpMode::CubicBezier))),
            0, 2);
        const auto mode = static_cast<KeyframeInterpMode>(modeInt);
        bool anyOk = false;
        for (const auto& ref : refs) {
            if (ref.trackIdx >= tracks.size() || ref.keyIdx >= tracks[ref.trackIdx].keys.size()) continue;
            const auto& keys = tracks[ref.trackIdx].keys;
            const auto& k = keys[ref.keyIdx];
            float inT = k.inTangent;
            float outT = k.outTangent;
            if (payload.extras.count("inTangent") || payload.extras.count("outTangent")) {
                inT = static_cast<float>(payload.GetExtraDouble("inTangent", inT));
                outT = static_cast<float>(payload.GetExtraDouble("outTangent", outT));
            } else if (mode == KeyframeInterpMode::CubicBezier && std::fabs(inT) < 1e-5f && std::fabs(outT) < 1e-5f) {
                if (ref.keyIdx > 0u && ref.keyIdx + 1u < keys.size()) {
                    const double dtTotal = std::max(1e-3, keys[ref.keyIdx + 1u].time - keys[ref.keyIdx - 1u].time);
                    const float slope = static_cast<float>((keys[ref.keyIdx + 1u].value - keys[ref.keyIdx - 1u].value) / dtTotal);
                    inT = slope;
                    outT = slope;
                } else {
                    inT = 0.45f;
                    outT = 0.45f;
                }
            } else if (mode == KeyframeInterpMode::Linear) {
                inT = 0.0f;
                outT = 0.0f;
            }
            if (sequencerEditor_.SetKeyTangents(ref.trackIdx, ref.keyIdx, inT, outT, mode, "Sequencer.TangentMode")) {
                anyOk = true;
            }
        }
        if (anyOk) {
            transactionBus_.BreakCoalesceChain();
            SyncSequencerToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
        }
        return anyOk;
    });

}

} // namespace aero_studio
