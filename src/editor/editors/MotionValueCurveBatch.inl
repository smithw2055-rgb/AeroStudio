// Included by MotionAuthoringController.cpp.
bool MotionAuthoringController::MoveValueCurveKeys(
    std::uint32_t clipLocal,const std::vector<std::pair<std::uint32_t,std::uint32_t>>& selected,
    float delta,std::vector<std::pair<std::uint32_t,std::uint32_t>>& remapped) {
    using namespace aero::motion;
    remapped.clear();
    if (!loaded_ || IsAnim2d() || playing_ || liveDragActive_ || clipLocal!=activeClipIdx_ ||
        selected.empty() || !std::isfinite(delta) || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto board=ActiveArtboardIndex();
    if (board>=doc.artboards.size()) return false;
    const auto clips=doc.artboards[board].clipsRange;
    if (clipLocal>=clips.count) return false;
    const auto& clip=doc.clips[clips.offset+clipLocal];
    auto refs=selected;
    std::sort(refs.begin(),refs.end());
    if (std::adjacent_find(refs.begin(),refs.end())!=refs.end()) return false;
    float earliest=clip.durationSec,latest=0.0f;
    for (const auto& r:refs) {
        if (r.first>=clip.tracksRange.count) return false;
        const auto& track=doc.tracks[clip.tracksRange.offset+r.first];
        if ((track.valueKind!=MotionTrackValueKind::Float && track.valueKind!=MotionTrackValueKind::SpringFloat) ||
            r.second>=track.keyFramesRange.count) return false;
        const float time=doc.keyFrames[track.keyFramesRange.offset+r.second].timeSec;
        if (!std::isfinite(time) || time<0.0f || time>clip.durationSec) return false;
        earliest=std::min(earliest,time);
        latest=std::max(latest,time);
    }
    delta=std::clamp(delta,-earliest,clip.durationSec-latest);
    if (std::fabs(delta)<=1e-6f) return false;
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc,builder);
    std::vector<std::pair<std::uint32_t,std::uint32_t>> output;
    for (std::size_t i=0u;i<refs.size();) {
        const auto track=refs[i].first;
        const auto range=builder.tracks[clip.tracksRange.offset+track].keyFramesRange;
        std::vector<std::pair<MotionKeyFrameDef,bool>> rows;
        rows.reserve(range.count);
        for (std::uint32_t k=0u;k<range.count;++k) {
            auto key=builder.keyFrames[range.offset+k];
            const bool move=i<refs.size() && refs[i].first==track && refs[i].second==k;
            if (move) { key.timeSec+=delta; ++i; }
            rows.emplace_back(key,move);
        }
        std::stable_sort(rows.begin(),rows.end(),[](const auto& a,const auto& b) {return a.first.timeSec<b.first.timeSec;});
        for (std::uint32_t k=0u;k<range.count;++k) {
            if (k>0u && (rows[k-1u].second || rows[k].second) &&
                std::fabs(rows[k].first.timeSec-rows[k-1u].first.timeSec)<=1e-4f) return false;
            builder.keyFrames[range.offset+k]=rows[k].first;
            if (rows[k].second) output.emplace_back(track,k);
        }
    }
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !builder.BuildAmobBytes(after,nullptr)) return false;
    if (!RestoreAmobSnapshot(after)) { (void)RestoreAmobSnapshot(before); return false; }
    if (!CommitAmobSnapshotChange("Move Motion Curve Keys",std::move(before),std::move(after))) return false;
    remapped=std::move(output);
    return true;
}
