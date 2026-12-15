// Included in MotionAuthoringController.cpp, inside aero_studio.
namespace {
std::uint32_t ShapeListenerTarget(const aero::motion::MotionDocumentView& doc, std::uint32_t artboard,std::uint32_t local) {
    using namespace aero::motion;
    if (artboard>=doc.artboards.size()) return kMotionInvalidIndex;
    const auto nodes=doc.artboards[artboard].nodesRange;
    if (local>=nodes.count || nodes.offset+local>=doc.nodes.size()) return kMotionInvalidIndex;
    const auto global=nodes.offset+local;
    return doc.nodes[global].kind==MotionNodeKind::Shape ? global : kMotionInvalidIndex;
}
}

std::vector<MotionShapeListenerView> MotionAuthoringController::GetShapeListeners(std::uint32_t shapeNodeIndex) const {
    using namespace aero::motion;
    std::vector<MotionShapeListenerView> out;
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView()) return out;
    const auto& doc=cachedDocOwner_.View();
    const auto node=ShapeListenerTarget(doc,ActiveArtboardIndex(),shapeNodeIndex);
    if (node==kMotionInvalidIndex) return out;
    for (std::uint32_t i=0u;i<doc.listeners.size();++i) {
        const auto& listener=doc.listeners[i];
        if (listener.targetNodeIdx==node)
            out.push_back({i,listener.stateMachineIdx,listener.inputIdx,listener.eventType,listener.actionType,listener.value});
    }
    return out;
}

bool MotionAuthoringController::CommitShapeListenerEdit(
    const aero::motion::MotionDocumentBuilder& builder, std::string description) {
    std::vector<std::uint8_t> before,after;
    if (!CaptureAmobSnapshot(before) || !builder.BuildAmobBytes(after,nullptr)) return false;
    if (before==after) return true;
    if (!RestoreAmobSnapshot(after)) {
        (void)RestoreAmobSnapshot(before);
        return false;
    }
    return CommitAmobSnapshotChange(std::move(description),std::move(before),std::move(after));
}

bool MotionAuthoringController::UpsertShapeListener(std::uint32_t shapeNodeIndex, std::uint32_t stateMachineIndex,
    std::uint8_t eventType, std::uint8_t actionType, std::uint32_t inputIndex, float value, std::uint32_t replaceIndex) {
    using namespace aero::motion;
    if (!loaded_ || !session_ || IsAnim2d() || liveDragActive_ || !EnsureCachedDocView() ||
        (eventType>5u || eventType==4u) || actionType>2u || !std::isfinite(value)) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto node=ShapeListenerTarget(doc,ActiveArtboardIndex(),shapeNodeIndex);
    if (node==kMotionInvalidIndex || stateMachineIndex>=doc.stateMachines.size()) return false;
    const auto machines=doc.artboards[ActiveArtboardIndex()].stateMachinesRange;
    if (stateMachineIndex<machines.offset || stateMachineIndex-machines.offset>=machines.count) return false;
    const auto range=doc.stateMachines[stateMachineIndex].inputsRange;
    if (inputIndex>=range.count || range.offset+inputIndex>=doc.smInputs.size()) return false;
    const auto kind=doc.smInputs[range.offset+inputIndex].kind;
    const auto expected=actionType==0u ? MotionSmInputKind::Number :
        (actionType==1u ? MotionSmInputKind::Bool : MotionSmInputKind::Trigger);
    if (kind!=expected) return false;
    if (actionType==1u) value=value!=0.0f ? 1.0f : 0.0f;
    if (actionType==2u) value=0.0f;

    if (replaceIndex!=kMotionInvalidIndex) {
        if (replaceIndex>=doc.listeners.size() || doc.listeners[replaceIndex].targetNodeIdx!=node) return false;
    } else {
        // Imported files can have multiple actions for one event. Require explicit selection
        // in that case instead of silently overwriting an unrelated action.
        for (std::uint32_t i=0u;i<doc.listeners.size();++i) {
            const auto& listener=doc.listeners[i];
            if (listener.targetNodeIdx!=node || listener.stateMachineIdx!=stateMachineIndex ||
                listener.eventType!=eventType) continue;
            if (replaceIndex!=kMotionInvalidIndex) return false;
            replaceIndex=i;
        }
    }
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc,builder);
    const bool replacing=replaceIndex!=kMotionInvalidIndex;
    MotionListenerDef listener=replacing ? builder.listeners[replaceIndex] : MotionListenerDef{};
    const char* eventNames[] = {"Hover Enter", "Hover Exit", "Pointer Down", "Pointer Up", "", "Click"};
    if (!replacing || listener.eventType!=eventType) listener.name=builder.InternString(eventNames[eventType]);
    listener.targetNodeIdx=node;
    listener.stateMachineIdx=stateMachineIndex;
    listener.inputIdx=inputIndex;
    listener.eventType=eventType;
    listener.actionType=actionType;
    listener.value=value;
    if (replacing) builder.listeners[replaceIndex]=listener;
    else builder.listeners.push_back(listener);
    return CommitShapeListenerEdit(builder,replacing ? "Edit Shape Listener" : "Add Shape Listener");
}

bool MotionAuthoringController::RemoveShapeListener(std::uint32_t shapeNodeIndex, std::uint32_t listenerIndex) {
    using namespace aero::motion;
    if (!loaded_ || !session_ || IsAnim2d() || liveDragActive_ || !EnsureCachedDocView()) return false;
    const auto& doc=cachedDocOwner_.View();
    const auto node=ShapeListenerTarget(doc,ActiveArtboardIndex(),shapeNodeIndex);
    if (node==kMotionInvalidIndex || listenerIndex>=doc.listeners.size() ||
        doc.listeners[listenerIndex].targetNodeIdx!=node) return false;
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc,builder);
    builder.listeners.erase(builder.listeners.begin()+listenerIndex);
    return CommitShapeListenerEdit(builder,"Remove Shape Listener");
}
