#include "aero_engine/runtime/EngineWorld.hpp"

#include <cmath>

namespace aero_engine {

namespace {

thread_local EngineWorld* gActiveWorld = nullptr;
thread_local double gActiveDeltaTime = 0.016;

struct ScopedActiveWorld {
    EngineWorld* prevWorld = nullptr;
    double prevDt = 0.016;
    ScopedActiveWorld(EngineWorld* w, double dt) noexcept
        : prevWorld(gActiveWorld), prevDt(gActiveDeltaTime) {
        gActiveWorld = w;
        gActiveDeltaTime = dt;
    }
    ~ScopedActiveWorld() noexcept {
        gActiveWorld = prevWorld;
        gActiveDeltaTime = prevDt;
    }
};

} // namespace

void EngineWorld::ScriptHookLog(std::string message) {
    if (gActiveWorld) {
        gActiveWorld->AppendConsoleLog(std::move(message));
    }
}

double EngineWorld::ScriptHookGetDeltaTime() noexcept {
    return gActiveDeltaTime;
}

bool EngineWorld::ScriptHookIsActionPressed(const std::string& action) noexcept {
    return gActiveWorld ? gActiveWorld->IsInputActionPressed(action) : false;
}

bool EngineWorld::ScriptHookTranslateEntity(std::int64_t docEntityId, double dx, double dy, double dz) {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime()) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(docEntityId));
    if (reid == 0) return false;
    auto tr = gActiveWorld->SceneRuntime()->getLocalTransform(reid);
    tr.position.x = tr.position.x + realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(dx * 256.0)));
    tr.position.y = tr.position.y + realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(dy * 256.0)));
    tr.position.z = tr.position.z + realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(dz * 256.0)));
    gActiveWorld->SceneRuntime()->setLocalTransform(reid, tr);
    return true;
}

bool EngineWorld::ScriptHookSetEntityPosition(std::int64_t docEntityId, double x, double y, double z) {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime()) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(docEntityId));
    if (reid == 0) return false;
    auto tr = gActiveWorld->SceneRuntime()->getLocalTransform(reid);
    tr.position.x = realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(x * 256.0)));
    tr.position.y = realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(y * 256.0)));
    tr.position.z = realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(z * 256.0)));
    gActiveWorld->SceneRuntime()->setLocalTransform(reid, tr);
    return true;
}

double EngineWorld::ScriptHookGetEntityPositionX(std::int64_t docEntityId) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime()) return 0.0;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(docEntityId));
    if (reid == 0) return 0.0;
    return static_cast<double>(gActiveWorld->SceneRuntime()->getLocalTransform(reid).position.x.raw) / 256.0;
}

double EngineWorld::ScriptHookGetEntityPositionY(std::int64_t docEntityId) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime()) return 0.0;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(docEntityId));
    if (reid == 0) return 0.0;
    return static_cast<double>(gActiveWorld->SceneRuntime()->getLocalTransform(reid).position.y.raw) / 256.0;
}

double EngineWorld::ScriptHookGetEntityPositionZ(std::int64_t docEntityId) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime()) return 0.0;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(docEntityId));
    if (reid == 0) return 0.0;
    return static_cast<double>(gActiveWorld->SceneRuntime()->getLocalTransform(reid).position.z.raw) / 256.0;
}

EngineWorld::~EngineWorld() noexcept {
    Shutdown();
}

void EngineWorld::Shutdown() noexcept {
    sceneRuntime_.reset();
    scriptRuntime_.reset();
    liveEntities_.clear();
    docOrFlatIdToRuntime_.clear();
    runtimeToLiveIndex_.clear();
}

realscript::runtime::Value EngineWorld::ToRuntimeValue(const ScenePropertyValue& prop) {
    using realscript::runtime::Value;
    if (const auto* b = std::get_if<bool>(&prop.data)) return Value{*b};
    if (const auto* i = std::get_if<std::int64_t>(&prop.data)) return Value{*i};
    if (const auto* d = std::get_if<double>(&prop.data)) return Value{*d};
    if (const auto* s = std::get_if<std::string>(&prop.data)) return Value{*s};
    if (const auto* u = std::get_if<std::uint64_t>(&prop.data)) return Value{static_cast<std::int64_t>(*u)};
    return Value{};
}

ScenePropertyValue EngineWorld::FromRuntimeValue(const realscript::runtime::Value& val) {
    bool b = false;
    if (val.tryGetBool(b)) return ScenePropertyValue(b);
    std::int64_t i = 0;
    if (val.tryGetInt64(i)) return ScenePropertyValue(i);
    double d = 0.0;
    if (val.tryGetDouble(d)) return ScenePropertyValue(d);
    float f = 0.0f;
    if (val.tryGetFloat(f)) return ScenePropertyValue(static_cast<double>(f));
    if (const auto* sp = std::get_if<std::string>(&val)) return ScenePropertyValue(*sp);
    return ScenePropertyValue{};
}

bool EngineWorld::InitializeFromProgram(
    const realscript::game::GameProgram& program,
    const SceneDocument& sceneDoc,
    realscript::game::SceneExecutionMode mode,
    const PrefabResolverFn& resolver,
    std::string* outError) {
    Shutdown();
    if (!program.valid()) {
        if (outError) *outError = "Cannot initialize EngineWorld: GameProgram is invalid";
        return false;
    }

    scriptRuntime_ = std::make_unique<realscript::game::ScriptRuntime>(program);
    sceneRuntime_ = std::make_unique<realscript::game::SceneScriptRuntime>(*scriptRuntime_);
    sceneRuntime_->setExecutionMode(mode);

    liveEntities_ = sceneDoc.Flatten(resolver);

    std::unordered_map<std::uint64_t, realscript::game::SceneEntityId> flatIdToReId;
    for (std::size_t i = 0; i < liveEntities_.size(); ++i) {
        const EntityRecord& e = liveEntities_[i].resolved;
        const auto reid = sceneRuntime_->spawnGenerationalEntity(e.name);
        flatIdToReId[e.id] = reid;
        runtimeToLiveIndex_[reid] = i;
        if (liveEntities_[i].documentEntityId != 0 && liveEntities_[i].prefabSubEntityId == 0) {
            docOrFlatIdToRuntime_[liveEntities_[i].documentEntityId] = reid;
        }
        docOrFlatIdToRuntime_[e.id] = reid;

        sceneRuntime_->setEntityActive(reid, e.active);
        sceneRuntime_->setLocalTransform(reid, e.localTransform.ToDeterministic());

        if (e.collider2D.has_value()) {
            realscript::game::SceneCollider2D col{};
            col.halfExtents = realscript::game::Vec2{
                realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(e.collider2D->halfExtents.x * 256.0f))),
                realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(e.collider2D->halfExtents.y * 256.0f)))};
            col.isTrigger = e.collider2D->isTrigger;
            col.layerMask = e.collider2D->layerMask;
            col.collisionLayer = e.collider2D->layerMask;
            col.collisionMask = 0xFFFFFFFFu;
            sceneRuntime_->setEntityCollider2D(reid, col);
        }

        if (e.collider3D.has_value()) {
            realscript::game::SceneCollider3D col{};
            col.halfExtents = realscript::game::Vec3{
                realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(e.collider3D->halfExtents.x * 256.0f))),
                realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(e.collider3D->halfExtents.y * 256.0f))),
                realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(e.collider3D->halfExtents.z * 256.0f)))};
            col.isTrigger = e.collider3D->isTrigger;
            col.layerMask = e.collider3D->layerMask;
            col.collisionLayer = e.collider3D->layerMask;
            col.collisionMask = 0xFFFFFFFFu;
            sceneRuntime_->setEntityCollider3D(reid, col);
        }
    }

    // Second pass: parent hierarchy & attach script components + initial field values
    ScopedActiveWorld activeScope(this, 0.0);
    for (std::size_t i = 0; i < liveEntities_.size(); ++i) {
        const EntityRecord& e = liveEntities_[i].resolved;
        const auto reid = flatIdToReId[e.id];
        if (e.parentId != 0) {
            const auto pIt = flatIdToReId.find(e.parentId);
            if (pIt != flatIdToReId.end()) {
                sceneRuntime_->setParent(reid, pIt->second);
                // Preserve authored local transform after reparent
                sceneRuntime_->setLocalTransform(reid, e.localTransform.ToDeterministic());
            }
        }
        for (const auto& sc : e.scripts) {
            if (sc.canonicalTypeName.empty()) continue;
            if (!sceneRuntime_->attachComponent(reid, sc.canonicalTypeName)) {
                continue;
            }
            sceneRuntime_->setComponentEnabled(reid, sc.canonicalTypeName, sc.enabled);
            for (const auto& [propName, propVal] : sc.properties) {
                const auto rv = ToRuntimeValue(propVal);
                if (!sceneRuntime_->setInspectorMember(reid, sc.canonicalTypeName, propName, rv)) {
                    if (auto* obj = sceneRuntime_->getComponent(reid, sc.canonicalTypeName)) {
                        realscript::runtime::RuntimeError ignoreErr{};
                        (void)scriptRuntime_->setMember(*obj, propName, rv, ignoreErr);
                    }
                }
            }
        }
    }

    if (mode == realscript::game::SceneExecutionMode::Play) {
        sceneRuntime_->start();
        SyncRuntimeTransformsToLiveEntities();
    }
    return true;
}

void EngineWorld::StepPlayFrame(double deltaTime) {
    if (!sceneRuntime_) return;
    lastDeltaTime_ = deltaTime;
    ScopedActiveWorld scope(this, deltaTime);

    sceneRuntime_->stepPhysics2D();
    sceneRuntime_->stepPhysics3D();
    sceneRuntime_->fixedUpdate(deltaTime);
    sceneRuntime_->update(deltaTime);
    sceneRuntime_->lateUpdate(deltaTime);
    sceneRuntime_->flushEvents();
    sceneRuntime_->flushDestroyedEntities();
    sceneRuntime_->advanceInputTick();

    SyncRuntimeTransformsToLiveEntities();
}

void EngineWorld::SyncFromRestoredSnapshot() {
    if (!sceneRuntime_) return;
    const auto reids = sceneRuntime_->entities();
    if (reids.size() == liveEntities_.size()) {
        docOrFlatIdToRuntime_.clear();
        runtimeToLiveIndex_.clear();
        for (std::size_t i = 0; i < reids.size(); ++i) {
            const auto reid = reids[i];
            runtimeToLiveIndex_[reid] = i;
            docOrFlatIdToRuntime_[liveEntities_[i].resolved.id] = reid;
            if (liveEntities_[i].documentEntityId != 0 && liveEntities_[i].prefabSubEntityId == 0) {
                docOrFlatIdToRuntime_[liveEntities_[i].documentEntityId] = reid;
            }
        }
    }
    SyncRuntimeTransformsToLiveEntities();
}

bool EngineWorld::StepEditorTools(
    double deltaTime,
    const realscript::game::ScriptMetadataRegistry& metadata,
    std::uint64_t instructionBudget,
    std::string* outBudgetTrapError) {
    if (!sceneRuntime_ || !scriptRuntime_) return true;
    ScopedActiveWorld scope(this, deltaTime);

    realscript::runtime::ExecutionOptions opts{};
    opts.limits.instructionBudget = instructionBudget;
    sceneRuntime_->setExecutionOptions(opts);
    sceneRuntime_->clearErrors();

    bool clean = true;
    for (std::size_t i = 0; i < liveEntities_.size(); ++i) {
        const EntityRecord& e = liveEntities_[i].resolved;
        if (!e.active) continue;
        const auto reid = LookupRuntimeEntity(e.id);
        if (reid == 0) continue;

        for (const auto& sc : e.scripts) {
            if (!sc.enabled) continue;
            const bool isEditTool =
                metadata.findTypeAttribute(sc.canonicalTypeName, "ExecuteInEditMode") != nullptr ||
                metadata.findTypeAttribute(sc.canonicalTypeName, "Tool") != nullptr;
            if (!isEditTool) continue;

            auto* compObj = sceneRuntime_->getComponent(reid, sc.canonicalTypeName);
            if (!compObj) continue;
            auto method = scriptRuntime_->findMethod(compObj->type(), "OnEditorUpdate", 1u);
            if (!method.has_value()) continue;

            std::vector<realscript::runtime::Value> args{realscript::runtime::Value{deltaTime}};
            const auto callRes = scriptRuntime_->invoke(*compObj, *method, args, opts);
            if (!callRes.succeeded) {
                clean = false;
                if (outBudgetTrapError) {
                    *outBudgetTrapError = sc.canonicalTypeName + "::OnEditorUpdate halted: " + callRes.error.message;
                }
            }
        }
    }

    SyncRuntimeTransformsToLiveEntities();
    return clean;
}

realscript::game::SceneHotReloadReport EngineWorld::HotReloadScripts(
    const realscript::game::GameProgram& newProgram,
    const realscript::game::ScriptMetadataRegistry* metadata) {
    if (!sceneRuntime_) return {};
    ScopedActiveWorld scope(this, lastDeltaTime_);
    auto report = sceneRuntime_->hotReload(newProgram, metadata);
    SyncRuntimeTransformsToLiveEntities();
    return report;
}

bool EngineWorld::SetLiveScriptProperty(
    std::uint64_t documentEntityId,
    const std::string& canonicalTypeName,
    const std::string& memberName,
    const ScenePropertyValue& value) {
    if (!sceneRuntime_ || !scriptRuntime_) return false;
    const auto reid = LookupRuntimeEntity(documentEntityId);
    if (reid == 0) return false;
    const auto rv = ToRuntimeValue(value);
    if (sceneRuntime_->setInspectorMember(reid, canonicalTypeName, memberName, rv)) {
        return true;
    }
    if (auto* obj = sceneRuntime_->getComponent(reid, canonicalTypeName)) {
        realscript::runtime::RuntimeError err{};
        return scriptRuntime_->setMember(*obj, memberName, rv, err);
    }
    return false;
}

bool EngineWorld::ReadLiveScriptProperty(
    std::uint64_t documentEntityId,
    const std::string& canonicalTypeName,
    const std::string& memberName,
    ScenePropertyValue& outValue) const {
    if (!sceneRuntime_ || !scriptRuntime_) return false;
    const auto reid = LookupRuntimeEntity(documentEntityId);
    if (reid == 0) return false;
    const auto* obj = sceneRuntime_->getComponent(reid, canonicalTypeName);
    if (!obj) return false;
    realscript::runtime::RuntimeError err{};
    const auto valOpt = scriptRuntime_->getMember(*obj, memberName, err);
    if (!valOpt.has_value()) return false;
    outValue = FromRuntimeValue(*valOpt);
    return true;
}

bool EngineWorld::SetLiveTransformProperty(
    std::uint64_t documentEntityId,
    std::string_view propSubPath,
    const ScenePropertyValue& value) {
    if (!sceneRuntime_) return false;
    const auto reid = LookupRuntimeEntity(documentEntityId);
    if (reid == 0) return false;
    const auto liveIt = runtimeToLiveIndex_.find(reid);
    if (liveIt == runtimeToLiveIndex_.end()) return false;

    EntityRecord& liveRec = liveEntities_[liveIt->second].resolved;
    const std::string fullPath = "Transform/" + std::string(propSubPath);
    if (!SceneDocument::SetEntityProperty(liveRec, fullPath, value)) {
        return false;
    }
    sceneRuntime_->setLocalTransform(reid, liveRec.localTransform.ToDeterministic());
    return true;
}

void EngineWorld::SetInputAction(const std::string& action, bool pressed) {
    if (sceneRuntime_) {
        sceneRuntime_->setInputAction(action, pressed);
    }
}

bool EngineWorld::IsInputActionPressed(const std::string& action) const noexcept {
    return sceneRuntime_ ? sceneRuntime_->isInputActionPressed(action) : false;
}

realscript::game::SceneEntityId EngineWorld::LookupRuntimeEntity(std::uint64_t documentEntityId) const noexcept {
    const auto it = docOrFlatIdToRuntime_.find(documentEntityId);
    return it != docOrFlatIdToRuntime_.end() ? it->second : 0;
}

void EngineWorld::SyncRuntimeTransformsToLiveEntities() {
    if (!sceneRuntime_) return;
    for (const auto& [reid, idx] : runtimeToLiveIndex_) {
        if (!sceneRuntime_->isEntityAlive(reid) || idx >= liveEntities_.size()) continue;
        liveEntities_[idx].resolved.localTransform =
            FloatTransform3D::FromDeterministic(sceneRuntime_->getLocalTransform(reid));
        liveEntities_[idx].resolved.active = sceneRuntime_->isEntityActiveSelf(reid);
    }
}

} // namespace aero_engine
