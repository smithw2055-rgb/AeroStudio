// Included by MotionAuthoringController.cpp within namespace aero_studio.
namespace {
using PaintLayer = MotionAuthoringController::MotionVectorPaintInfo;
using namespace aero::motion;

struct EditableMotionPaint {
    MotionPaintDef paint;
    std::vector<MotionPaintStopDef> stops;
};

std::uint32_t PaintStackNode(const MotionDocumentView& doc, std::uint32_t board, std::uint32_t local) {
    if (board >= doc.artboards.size()) return kMotionInvalidIndex;
    const auto range=doc.artboards[board].nodesRange;
    if (local>=range.count || range.offset>=doc.nodes.size() || local>=doc.nodes.size()-range.offset)
        return kMotionInvalidIndex;
    const auto global=range.offset+local;
    return doc.nodes[global].kind==MotionNodeKind::Shape ? global : kMotionInvalidIndex;
}

std::vector<EditableMotionPaint> ReadMotionPaintStack(const MotionDocumentView& doc, Range32 range) {
    std::vector<EditableMotionPaint> out;
    for (const auto& paint:doc.paints.subspan(range.offset,range.count)) {
        const auto stops=doc.paintStops.subspan(paint.stopsRange.offset,paint.stopsRange.count);
        EditableMotionPaint item{paint,{}};
        if (!stops.empty()) item.stops.assign(stops.begin(), stops.end());
        out.push_back(std::move(item));
    }
    return out;
}

// Repack all owners so repeated edits do not leave orphan paint/stop tables in the file.
void RepackMotionPaintStack(const MotionDocumentView& doc, MotionDocumentBuilder& b, std::uint32_t target,
    const std::vector<EditableMotionPaint>& layers) {
    b.paints.clear();
    b.paintStops.clear();
    const auto append=[&](const std::vector<EditableMotionPaint>& stack) {
        const auto offset=static_cast<std::uint32_t>(b.paints.size());
        for (const auto& layer:stack) {
            auto p=layer.paint;
            p.stopsRange={static_cast<std::uint32_t>(b.paintStops.size()),static_cast<std::uint32_t>(layer.stops.size())};
            b.paintStops.insert(b.paintStops.end(),layer.stops.begin(),layer.stops.end());
            b.paints.push_back(p);
        }
        return Range32{offset,static_cast<std::uint32_t>(stack.size())};
    };
    for (std::size_t i=0;i<b.artboards.size();++i)
        b.artboards[i].bgPaintsRange=append(ReadMotionPaintStack(doc,doc.artboards[i].bgPaintsRange));
    for (std::size_t i=0;i<b.nodes.size();++i)
        b.nodes[i].paintsRange=i==target ? append(layers) : append(ReadMotionPaintStack(doc,doc.nodes[i].paintsRange));
}

bool ValidMotionPaintParameters(const PaintLayer& p) {
    if (p.style<1u || p.style>3u || !std::isfinite(p.opacity) || p.opacity<0.0f || p.opacity>1.0f ||
        !std::isfinite(p.width) || p.width<0.0f || p.width>1024.0f ||
        !std::isfinite(p.x0) || !std::isfinite(p.y0) || !std::isfinite(p.x1) || !std::isfinite(p.y1) ||
        p.stops.size()>64u) return false;
    if (p.style==1u) return p.stops.empty();
    if (p.stops.size()<2u || std::hypot(p.x1-p.x0,p.y1-p.y0)<1e-4f) return false;
    return std::all_of(p.stops.begin(),p.stops.end(),[](const auto& stop) {
        return std::isfinite(stop.first) && stop.first>=0.0f && stop.first<=1.0f;
    });
}
} // namespace

std::vector<MotionAuthoringController::MotionVectorPaintInfo>
MotionAuthoringController::GetMotionVectorPaints(std::uint32_t node) const {
    std::vector<MotionVectorPaintInfo> out;
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView()) return out;
    const auto& doc=cachedDocOwner_.View();
    const auto target=PaintStackNode(doc,ActiveArtboardIndex(),node);
    if (target==aero::motion::kMotionInvalidIndex) return out;
    const auto layers=ReadMotionPaintStack(doc,doc.nodes[target].paintsRange);
    for (const auto& entry:layers) {
        const auto& p=entry.paint;
        MotionVectorPaintInfo row{};
        row.index=static_cast<std::uint32_t>(out.size());
        row.style=static_cast<std::uint8_t>(p.style); row.stroke=p.isStroke!=0; row.enabled=p.enabled!=0;
        row.argb=p.solidArgb; row.opacity=p.opacity; row.width=p.strokeThickness;
        row.x0=p.gradX0; row.y0=p.gradY0; row.x1=p.gradX1; row.y1=p.gradY1;
        for (const auto& s:entry.stops) row.stops.emplace_back(s.position,s.argb);
        out.push_back(std::move(row));
    }
    return out;
}

bool MotionAuthoringController::CommitVectorPaintStackEdit(
    const aero::motion::MotionDocumentBuilder& builder,std::string description) {
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !builder.BuildAmobBytes(after,nullptr)) return false;
    if (before==after) return true;
    if (!RestoreAmobSnapshot(after)) {
        (void)RestoreAmobSnapshot(before);
        return false;
    }
    return CommitAmobSnapshotChange(std::move(description),std::move(before),std::move(after));
}

bool MotionAuthoringController::UpsertMotionVectorPaint(std::uint32_t node,const MotionVectorPaintInfo& p) {
    using namespace aero::motion;
    if (!loaded_ || IsAnim2d() || IsPlaying() || liveDragActive_ || !ValidMotionPaintParameters(p) ||
        !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto target=PaintStackNode(doc,ActiveArtboardIndex(),node);
    if (target==kMotionInvalidIndex) return false;
    auto layers=ReadMotionPaintStack(doc,doc.nodes[target].paintsRange);
    const bool isNew=p.index==kMotionInvalidIndex;
    if (isNew ? layers.size()>=64u : p.index>=layers.size()) return false;
    if (!isNew && layers[p.index].paint.style==MotionPaintStyle::CustomShader) return false;
    if (isNew) layers.emplace_back();
    auto& layer=layers[isNew?layers.size()-1u:p.index];
    auto oldStops=std::move(layer.stops);
    layer.paint.style=static_cast<MotionPaintStyle>(p.style);
    layer.paint.isStroke=p.stroke?1u:0u; layer.paint.enabled=p.enabled?1u:0u;
    layer.paint.solidArgb=p.argb; layer.paint.opacity=p.opacity; layer.paint.strokeThickness=p.width;
    layer.paint.gradX0=p.x0; layer.paint.gradY0=p.y0; layer.paint.gradX1=p.x1; layer.paint.gradY1=p.y1;
    for (std::size_t i=0;i<p.stops.size();++i) {
        auto stop=i<oldStops.size()?oldStops[i]:MotionPaintStopDef{};
        stop.position=p.stops[i].first; stop.argb=p.stops[i].second;
        layer.stops.push_back(stop);
    }
    std::stable_sort(layer.stops.begin(),layer.stops.end(),[](const auto& a,const auto& b) {
        return a.position<b.position;
    });
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc,builder);
    RepackMotionPaintStack(doc,builder,target,layers);
    return CommitVectorPaintStackEdit(builder,isNew?"Add Paint Layer":"Edit Paint Layer");
}

bool MotionAuthoringController::RemoveMotionVectorPaint(std::uint32_t node,std::uint32_t paintIndex) {
    using namespace aero::motion;
    if (!loaded_ || IsAnim2d() || IsPlaying() || liveDragActive_ || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto target=PaintStackNode(doc,ActiveArtboardIndex(),node);
    if (target==kMotionInvalidIndex) return false;
    auto layers=ReadMotionPaintStack(doc,doc.nodes[target].paintsRange);
    if (paintIndex>=layers.size()) return false;
    layers.erase(layers.begin()+paintIndex);
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc,builder);
    RepackMotionPaintStack(doc,builder,target,layers);
    return CommitVectorPaintStackEdit(builder,"Remove Paint Layer");
}

bool MotionAuthoringController::MoveMotionVectorPaint(std::uint32_t node,std::uint32_t paintIndex,int direction) {
    using namespace aero::motion;
    if (!loaded_ || IsAnim2d() || IsPlaying() || liveDragActive_ ||
        (direction!=-1 && direction!=1) || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto target=PaintStackNode(doc,ActiveArtboardIndex(),node);
    if (target==kMotionInvalidIndex) return false;
    auto layers=ReadMotionPaintStack(doc,doc.nodes[target].paintsRange);
    const auto next=static_cast<std::int64_t>(paintIndex)+direction;
    if (paintIndex>=layers.size() || next<0 || static_cast<std::size_t>(next)>=layers.size()) return false;
    std::swap(layers[paintIndex],layers[static_cast<std::size_t>(next)]);
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc,builder);
    RepackMotionPaintStack(doc,builder,target,layers);
    return CommitVectorPaintStackEdit(builder,"Reorder Paint Layers");
}
