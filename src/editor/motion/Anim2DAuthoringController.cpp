#include "aero_studio/editors/Anim2DAuthoringController.hpp"

#include <algorithm>
#include <cmath>

namespace aero_studio {
namespace {

using namespace aero_engine::anim2d;

Anim2DCurveTrack& FindOrCreateCurve(std::vector<Anim2DCurveTrack>& curves, Anim2DCurveChannel ch) {
    for (auto& ct : curves) {
        if (ct.channel == ch) return ct;
    }
    Anim2DCurveTrack nt{};
    nt.channel = ch;
    curves.push_back(std::move(nt));
    return curves.back();
}

void UpsertKeyInTrack(Anim2DCurveTrack& ct, const Anim2DCurveKey& key, std::int32_t replaceKeyIndex = -1) {
    if (replaceKeyIndex >= 0 && static_cast<std::size_t>(replaceKeyIndex) < ct.keys.size()) {
        ct.keys[static_cast<std::size_t>(replaceKeyIndex)] = key;
    } else {
        bool replaced = false;
        for (auto& existing : ct.keys) {
            if (std::fabs(existing.timeSec - key.timeSec) <= 1e-4f) {
                existing = key;
                replaced = true;
                break;
            }
        }
        if (!replaced) ct.keys.push_back(key);
    }
    std::stable_sort(ct.keys.begin(), ct.keys.end(), [](const Anim2DCurveKey& a, const Anim2DCurveKey& b) {
        return a.timeSec < b.timeSec;
    });
}

} // namespace

bool Anim2DV4AuthoringService::UpsertVisualCurveKey(
    Anim2DControllerAsset& asset,
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    Anim2DCurveChannel channel,
    const Anim2DCurveKey& key,
    std::int32_t replaceKeyIndex) {
    if (clipIdx >= asset.clips.size()) return false;
    auto& clip = asset.clips[clipIdx];
    if (vtIdx >= clip.visualTracks.size()) return false;
    auto& ct = FindOrCreateCurve(clip.visualTracks[vtIdx].curves, channel);
    UpsertKeyInTrack(ct, key, replaceKeyIndex);
    return true;
}

bool Anim2DV4AuthoringService::RemoveVisualCurveKey(
    Anim2DControllerAsset& asset,
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    Anim2DCurveChannel channel,
    std::uint32_t keyIdx) {
    if (clipIdx >= asset.clips.size()) return false;
    auto& clip = asset.clips[clipIdx];
    if (vtIdx >= clip.visualTracks.size()) return false;
    auto& curves = clip.visualTracks[vtIdx].curves;
    for (auto it = curves.begin(); it != curves.end(); ++it) {
        if (it->channel == channel) {
            if (keyIdx >= it->keys.size()) return false;
            it->keys.erase(it->keys.begin() + static_cast<std::ptrdiff_t>(keyIdx));
            if (it->keys.empty()) curves.erase(it);
            return true;
        }
    }
    return false;
}

bool Anim2DV4AuthoringService::UpsertRootMotionKey(
    Anim2DControllerAsset& asset,
    std::uint32_t clipIdx,
    Anim2DCurveChannel channel,
    const Anim2DCurveKey& key,
    std::int32_t replaceKeyIndex) {
    if (clipIdx >= asset.clips.size()) return false;
    if (channel != Anim2DCurveChannel::RootX && channel != Anim2DCurveChannel::RootY) return false;
    auto& clip = asset.clips[clipIdx];
    clip.hasRootMotion = true;
    auto& ct = FindOrCreateCurve(clip.rootMotionCurves, channel);
    UpsertKeyInTrack(ct, key, replaceKeyIndex);
    return true;
}

bool Anim2DV4AuthoringService::RemoveRootMotionKey(
    Anim2DControllerAsset& asset,
    std::uint32_t clipIdx,
    Anim2DCurveChannel channel,
    std::uint32_t keyIdx) {
    if (clipIdx >= asset.clips.size()) return false;
    auto& clip = asset.clips[clipIdx];
    for (auto it = clip.rootMotionCurves.begin(); it != clip.rootMotionCurves.end(); ++it) {
        if (it->channel == channel) {
            if (keyIdx >= it->keys.size()) return false;
            it->keys.erase(it->keys.begin() + static_cast<std::ptrdiff_t>(keyIdx));
            if (it->keys.empty()) clip.rootMotionCurves.erase(it);
            if (clip.rootMotionCurves.empty()) clip.hasRootMotion = false;
            return true;
        }
    }
    return false;
}

bool Anim2DV4AuthoringService::BulkAlignTrackPivots(
    Anim2DControllerAsset& asset,
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    float pivotX,
    float pivotY) {
    if (clipIdx >= asset.clips.size()) return false;
    auto& clip = asset.clips[clipIdx];
    if (vtIdx >= clip.visualTracks.size()) return false;
    auto& vt = clip.visualTracks[vtIdx];
    const float px = std::clamp(pivotX, 0.0f, 1.0f);
    const float py = std::clamp(pivotY, 0.0f, 1.0f);
    for (auto& vf : vt.frames) {
        vf.pivotX = px;
        vf.pivotY = py;
    }
    return !vt.frames.empty();
}

bool Anim2DV4AuthoringService::BulkOffsetTrackFrames(
    Anim2DControllerAsset& asset,
    std::uint32_t clipIdx,
    std::uint32_t vtIdx,
    float deltaX,
    float deltaY) {
    if (clipIdx >= asset.clips.size()) return false;
    auto& clip = asset.clips[clipIdx];
    if (vtIdx >= clip.visualTracks.size()) return false;
    auto& vt = clip.visualTracks[vtIdx];
    for (auto& vf : vt.frames) {
        vf.x += deltaX;
        vf.y += deltaY;
    }
    for (auto& ov : vt.dirOverrides) {
        if (ov.hasOffset) {
            ov.x += deltaX;
            ov.y += deltaY;
        }
    }
    return true;
}

bool Anim2DV4AuthoringService::BulkRetimeClip(
    Anim2DControllerAsset& asset,
    std::uint32_t clipIdx,
    float timeScale) {
    if (clipIdx >= asset.clips.size()) return false;
    const float s = std::clamp(timeScale, 0.1f, 10.0f);
    auto& clip = asset.clips[clipIdx];
    auto scaleCurves = [s](std::vector<Anim2DCurveTrack>& curves) {
        for (auto& ct : curves) {
            for (auto& k : ct.keys) k.timeSec = std::max(0.0f, k.timeSec * s);
        }
    };
    auto scaleKeyframes = [s](std::vector<Anim2DTrackKeyframe>& kfs) {
        for (auto& k : kfs) k.timeSec = std::max(0.0f, k.timeSec * s);
    };
    if (clip.explicitDurationSec > 1e-4f) clip.explicitDurationSec = std::max(0.02f, clip.explicitDurationSec * s);
    scaleCurves(clip.rootMotionCurves);
    for (auto& vt : clip.visualTracks) {
        for (auto& vf : vt.frames) {
            vf.startTimeSec = std::max(0.0f, vf.startTimeSec * s);
            vf.durationSec = std::max(0.01f, vf.durationSec * s);
        }
        scaleKeyframes(vt.keyframes);
        scaleCurves(vt.curves);
    }
    for (auto& m : clip.mounts) {
        m.startTimeSec = std::max(0.0f, m.startTimeSec * s);
        if (m.endTimeSec >= 0.0f) m.endTimeSec = std::max(m.startTimeSec + 0.01f, m.endTimeSec * s);
        scaleKeyframes(m.keyframes);
        scaleCurves(m.curves);
    }
    for (auto& a : clip.audios) {
        a.timeSec = std::max(0.0f, a.timeSec * s);
        scaleKeyframes(a.keyframes);
        scaleCurves(a.curves);
    }
    for (auto& e : clip.events) {
        e.timeSec = std::max(0.0f, e.timeSec * s);
    }
    for (auto& w : clip.windows) {
        w.startTimeSec = std::max(0.0f, w.startTimeSec * s);
        if (w.endTimeSec >= 0.0f) w.endTimeSec = std::max(w.startTimeSec + 0.01f, w.endTimeSec * s);
    }
    return true;
}

bool Anim2DV4AuthoringService::BulkRetimeRange(
    Anim2DControllerAsset& asset,
    std::uint32_t clipIdx,
    float rangeStartSec,
    float rangeEndSec,
    float timeScale) {
    if (clipIdx >= asset.clips.size()) return false;
    const float r0 = std::max(0.0f, rangeStartSec);
    const float r1 = std::max(r0 + 0.01f, rangeEndSec);
    const float s = std::clamp(timeScale, 0.1f, 10.0f);
    const float deltaAfter = (r1 - r0) * (s - 1.0f);
    auto mapT = [r0, r1, s, deltaAfter](float t) -> float {
        if (t <= r0) return t;
        if (t <= r1) return r0 + (t - r0) * s;
        return std::max(0.0f, t + deltaAfter);
    };
    auto mapCurves = [&mapT](std::vector<Anim2DCurveTrack>& curves) {
        for (auto& ct : curves) {
            for (auto& k : ct.keys) k.timeSec = mapT(k.timeSec);
        }
    };
    auto mapKeys = [&mapT](std::vector<Anim2DTrackKeyframe>& kfs) {
        for (auto& k : kfs) k.timeSec = mapT(k.timeSec);
    };
    auto& clip = asset.clips[clipIdx];
    if (clip.explicitDurationSec > 1e-4f) {
        clip.explicitDurationSec = std::max(0.02f, mapT(clip.explicitDurationSec));
    }
    mapCurves(clip.rootMotionCurves);
    for (auto& vt : clip.visualTracks) {
        for (auto& vf : vt.frames) {
            const float st = mapT(vf.startTimeSec);
            const float en = mapT(vf.startTimeSec + std::max(0.01f, vf.durationSec));
            vf.startTimeSec = st;
            vf.durationSec = std::max(0.01f, en - st);
        }
        mapKeys(vt.keyframes);
        mapCurves(vt.curves);
    }
    for (auto& m : clip.mounts) {
        m.startTimeSec = mapT(m.startTimeSec);
        if (m.endTimeSec >= 0.0f) m.endTimeSec = std::max(m.startTimeSec + 0.01f, mapT(m.endTimeSec));
        mapKeys(m.keyframes);
        mapCurves(m.curves);
    }
    for (auto& a : clip.audios) {
        a.timeSec = mapT(a.timeSec);
        mapKeys(a.keyframes);
        mapCurves(a.curves);
    }
    for (auto& e : clip.events) {
        e.timeSec = mapT(e.timeSec);
    }
    for (auto& w : clip.windows) {
        w.startTimeSec = mapT(w.startTimeSec);
        if (w.endTimeSec >= 0.0f) w.endTimeSec = std::max(w.startTimeSec + 0.01f, mapT(w.endTimeSec));
    }
    return true;
}

bool Anim2DV4AuthoringService::UpsertSkinSlotOverride(
    Anim2DControllerAsset& asset,
    std::string_view skinName,
    const Anim2DSkinOverride& ov) {
    if (skinName.empty() || ov.slotName.empty()) return false;
    Anim2DSkinDef* target = nullptr;
    for (auto& sk : asset.skins) {
        if (sk.name == skinName) { target = &sk; break; }
    }
    if (!target) {
        Anim2DSkinDef ns{};
        ns.name = std::string(skinName);
        asset.skins.push_back(std::move(ns));
        target = &asset.skins.back();
    }
    for (auto& existing : target->overrides) {
        if (existing.slotName == ov.slotName) {
            existing = ov;
            return true;
        }
    }
    target->overrides.push_back(ov);
    return true;
}

bool Anim2DV4AuthoringService::RemoveSkinSlotOverride(
    Anim2DControllerAsset& asset,
    std::string_view skinName,
    std::string_view slotName) {
    for (auto& sk : asset.skins) {
        if (sk.name == skinName) {
            const std::size_t before = sk.overrides.size();
            sk.overrides.erase(
                std::remove_if(sk.overrides.begin(), sk.overrides.end(),
                    [slotName](const Anim2DSkinOverride& ov) { return ov.slotName == slotName; }),
                sk.overrides.end());
            return sk.overrides.size() != before;
        }
    }
    return false;
}

bool Anim2DV4AuthoringService::AddSubStateMachine(
    Anim2DControllerAsset& asset,
    std::uint32_t layerIdx,
    std::string_view name,
    std::string_view entryChildName,
    std::string_view initialClipName,
    float editorX,
    float editorY,
    std::uint32_t* outSubSmIdx) {
    if (layerIdx >= asset.layers.size() || name.empty()) return false;
    auto& lay = asset.layers[layerIdx];
    const std::string subName(name);
    const std::string childName = entryChildName.empty() ? (subName + "_Entry") : std::string(entryChildName);

    Anim2DSmStateDef sub{};
    sub.name = subName;
    sub.kind = Anim2DSmStateKind::SubStateMachine;
    sub.subSmEntryState = childName;
    sub.editorX = editorX;
    sub.editorY = editorY;
    const std::uint32_t subIdx = static_cast<std::uint32_t>(lay.states.size());
    lay.states.push_back(std::move(sub));

    Anim2DSmStateDef child{};
    child.name = childName;
    child.kind = Anim2DSmStateKind::Clip;
    child.clipName = !initialClipName.empty()
        ? std::string(initialClipName)
        : (asset.clips.empty() ? std::string{} : asset.clips.front().name);
    child.parentSubSmName = subName;
    child.editorX = 120.0f;
    child.editorY = 120.0f;
    lay.states.push_back(std::move(child));

    Anim2DSmTransitionDef exitTr{};
    exitTr.fromState = childName;
    exitTr.toState = "@Exit";
    exitTr.hasExitTime = true;
    exitTr.exitTimeNormalized = 1.0f;
    lay.transitions.push_back(std::move(exitTr));

    if (outSubSmIdx) *outSubSmIdx = subIdx;
    return true;
}

bool Anim2DV4AuthoringService::AddBlendSpace1D(
    Anim2DControllerAsset& asset,
    std::uint32_t layerIdx,
    std::string_view name,
    std::string_view paramX,
    float editorX,
    float editorY,
    std::uint32_t* outStateIdx) {
    if (layerIdx >= asset.layers.size() || name.empty()) return false;
    auto& lay = asset.layers[layerIdx];
    Anim2DSmStateDef st{};
    st.name = std::string(name);
    st.kind = Anim2DSmStateKind::BlendSpace1D;
    st.blendParamX = paramX.empty() ? std::string("Speed") : std::string(paramX);
    st.editorX = editorX;
    st.editorY = editorY;
    if (!asset.clips.empty()) {
        Anim2DBlendPoint2D p0{};
        p0.clipName = asset.clips.front().name;
        p0.x = 0.0f;
        st.blendPoints.push_back(std::move(p0));
    }
    const std::uint32_t idx = static_cast<std::uint32_t>(lay.states.size());
    lay.states.push_back(std::move(st));
    if (outStateIdx) *outStateIdx = idx;
    return true;
}

bool Anim2DV4AuthoringService::PatchTransitionV4(
    Anim2DControllerAsset& asset,
    std::uint32_t layerIdx,
    std::uint32_t transitionLocalIdx,
    float fadeSec,
    std::int32_t priority,
    Anim2DInterruptSource interruptSource,
    bool hasExitTime,
    float exitTimeNormalized) {
    if (layerIdx >= asset.layers.size()) return false;
    auto& lay = asset.layers[layerIdx];
    if (transitionLocalIdx >= lay.transitions.size()) return false;
    auto& tr = lay.transitions[transitionLocalIdx];
    tr.durationSec = std::max(0.0f, fadeSec);
    tr.priority = priority;
    tr.interruptSource = interruptSource;
    tr.hasExitTime = hasExitTime;
    tr.exitTimeNormalized = std::clamp(exitTimeNormalized, 0.0f, 1.0f);
    return true;
}

bool Anim2DV4AuthoringService::AddWindowConditionToTransition(
    Anim2DControllerAsset& asset,
    std::uint32_t layerIdx,
    std::uint32_t transitionLocalIdx,
    Anim2DWindowKind kind,
    std::string_view tag) {
    if (layerIdx >= asset.layers.size()) return false;
    auto& lay = asset.layers[layerIdx];
    if (transitionLocalIdx >= lay.transitions.size()) return false;
    Anim2DSmCondDef c{};
    c.op = Anim2DCondOp::WindowActive;
    c.paramName = WindowKindToString(kind);
    c.windowTag = std::string(tag);
    lay.transitions[transitionLocalIdx].conditions.push_back(std::move(c));
    return true;
}

} // namespace aero_studio
