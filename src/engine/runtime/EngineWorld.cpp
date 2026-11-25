#include "aero_engine/runtime/EngineWorld.hpp"

#include <algorithm>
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

[[nodiscard]] realscript::game::Fixed DoubleToFixed(double v) noexcept {
    return realscript::game::Fixed::fromRaw(static_cast<std::int32_t>(std::lround(v * 256.0)));
}

[[nodiscard]] double FixedToDouble(realscript::game::Fixed f) noexcept {
    return static_cast<double>(f.raw) / 256.0;
}

[[nodiscard]] std::string NormalizeUniqueNameKey(std::string_view raw) {
    if (!raw.empty() && raw.front() == '%') {
        raw.remove_prefix(1u);
    }
    return std::string(raw);
}

[[nodiscard]] RigidBodyType ToRigidBodyType(int bodyType) noexcept {
    if (bodyType == 0) return RigidBodyType::Static;
    if (bodyType == 2) return RigidBodyType::Kinematic;
    return RigidBodyType::Dynamic;
}

[[nodiscard]] AudioVec3 RotateAudioVecByQuat(float qx, float qy, float qz, float qw, AudioVec3 v) noexcept {
    const float lenSq = qx * qx + qy * qy + qz * qz + qw * qw;
    if (lenSq < 1e-8f) {
        return v;
    }
    const float invLen = 1.0f / std::sqrt(lenSq);
    qx *= invLen;
    qy *= invLen;
    qz *= invLen;
    qw *= invLen;
    const float tx = 2.0f * (qy * v.z - qz * v.y);
    const float ty = 2.0f * (qz * v.x - qx * v.z);
    const float tz = 2.0f * (qx * v.y - qy * v.x);
    return AudioVec3{
        v.x + qw * tx + (qy * tz - qz * ty),
        v.y + qw * ty + (qz * tx - qx * tz),
        v.z + qw * tz + (qx * ty - qy * tx)
    };
}

void ApplyListenerWorldTransform(AudioEngine& audio, const realscript::game::Transform3D& tr) noexcept {
    const AudioVec3 pos{
        static_cast<float>(FixedToDouble(tr.position.x)),
        static_cast<float>(FixedToDouble(tr.position.y)),
        static_cast<float>(FixedToDouble(tr.position.z))};
    const float qx = static_cast<float>(FixedToDouble(tr.rotation.x));
    const float qy = static_cast<float>(FixedToDouble(tr.rotation.y));
    const float qz = static_cast<float>(FixedToDouble(tr.rotation.z));
    const float qw = static_cast<float>(FixedToDouble(tr.rotation.w));
    const AudioVec3 forward = RotateAudioVecByQuat(qx, qy, qz, qw, AudioVec3{0.0f, 0.0f, -1.0f});
    const AudioVec3 up = RotateAudioVecByQuat(qx, qy, qz, qw, AudioVec3{0.0f, 1.0f, 0.0f});
    audio.SetListenerTransform(pos, forward, up);
}

} // namespace

// ============================================================================
// InputMap
// ============================================================================

InputMap::InputMap() {
    ResetDefaultBindings();
}

std::uint32_t InputMap::NormalizeKeyCode(std::uint32_t keyCode) noexcept {
    if (keyCode >= static_cast<std::uint32_t>('a') && keyCode <= static_cast<std::uint32_t>('z')) {
        return keyCode - static_cast<std::uint32_t>('a') + static_cast<std::uint32_t>('A');
    }
    return keyCode;
}

std::uint32_t InputMap::FromAeroKeyCode(std::uint16_t aeroKeyCode) noexcept {
    switch (aeroKeyCode) {
        case 1u: return InputKey::Tab;
        case 2u: return InputKey::Enter;
        case 3u: return InputKey::Space;
        case 4u: return InputKey::Escape;
        case 7u: return InputKey::Left;
        case 8u: return InputKey::Right;
        case 9u: return InputKey::Up;
        case 10u: return InputKey::Down;
        default: break;
    }
    if (aeroKeyCode >= 15u && aeroKeyCode <= 40u) {
        return static_cast<std::uint32_t>('A' + (aeroKeyCode - 15u));
    }
    if (aeroKeyCode >= 41u && aeroKeyCode <= 50u) {
        return static_cast<std::uint32_t>('0' + (aeroKeyCode - 41u));
    }
    return static_cast<std::uint32_t>(aeroKeyCode);
}

void InputMap::ResetDefaultBindings() {
    actionKeyBindings_.clear();
    axisBindings_.clear();

    BindKey("Jump", InputKey::Space);
    BindKey("Fire", InputKey::Enter);
    BindKey("Fire", InputKey::F);
    BindKey("Cancel", InputKey::Escape);
    BindKey("MoveLeft", InputKey::A);
    BindKey("MoveLeft", InputKey::Left);
    BindKey("MoveRight", InputKey::D);
    BindKey("MoveRight", InputKey::Right);
    BindKey("MoveUp", InputKey::W);
    BindKey("MoveUp", InputKey::Up);
    BindKey("MoveDown", InputKey::S);
    BindKey("MoveDown", InputKey::Down);

    BindAxis2D("Move", InputKey::A, InputKey::D, InputKey::S, InputKey::W);
    BindAxis2D("Move", InputKey::Left, InputKey::Right, InputKey::Down, InputKey::Up);
}

void InputMap::ClearState() noexcept {
    keyStates_.clear();
    manualActionStates_.clear();
    manualAxisStates_.clear();
    previousActionStates_.clear();
}

void InputMap::BindKey(const std::string& action, std::uint32_t keyCode) {
    if (action.empty() || keyCode == 0u) return;
    const std::uint32_t norm = NormalizeKeyCode(keyCode);
    auto& keys = actionKeyBindings_[action];
    if (std::find(keys.begin(), keys.end(), norm) == keys.end()) {
        keys.push_back(norm);
    }
}

bool InputMap::UnbindKey(const std::string& action, std::uint32_t keyCode) {
    const auto it = actionKeyBindings_.find(action);
    if (it == actionKeyBindings_.end()) return false;
    const std::uint32_t norm = NormalizeKeyCode(keyCode);
    auto& keys = it->second;
    const auto kIt = std::find(keys.begin(), keys.end(), norm);
    if (kIt == keys.end()) return false;
    keys.erase(kIt);
    return true;
}

void InputMap::ClearActionBindings(const std::string& action) {
    actionKeyBindings_.erase(action);
}

void InputMap::BindAxis2D(
    const std::string& axisName,
    std::uint32_t negX,
    std::uint32_t posX,
    std::uint32_t negY,
    std::uint32_t posY) {
    if (axisName.empty()) return;
    axisBindings_[axisName].push_back(InputAxis2DBinding{
        NormalizeKeyCode(negX),
        NormalizeKeyCode(posX),
        NormalizeKeyCode(negY),
        NormalizeKeyCode(posY)});
}

void InputMap::ClearAxis2DBindings(const std::string& axisName) {
    axisBindings_.erase(axisName);
}

void InputMap::FeedKeyState(std::uint32_t keyCode, bool down) {
    if (keyCode == 0u) return;
    keyStates_[NormalizeKeyCode(keyCode)] = down;
}

void InputMap::SetActionOverride(const std::string& action, bool pressed) {
    if (action.empty()) return;
    manualActionStates_[action] = pressed;
}

void InputMap::SetAxis2DOverride(const std::string& axisName, PhysicsVec2 value) {
    if (axisName.empty()) return;
    manualAxisStates_[axisName] = value;
}

void InputMap::ClearAxis2DOverride(const std::string& axisName) {
    manualAxisStates_.erase(axisName);
}

bool InputMap::IsKeyDown(std::uint32_t keyCode) const noexcept {
    const auto it = keyStates_.find(NormalizeKeyCode(keyCode));
    return it != keyStates_.end() && it->second;
}

bool InputMap::IsActionPressed(const std::string& action) const noexcept {
    const auto mIt = manualActionStates_.find(action);
    if (mIt != manualActionStates_.end() && mIt->second) {
        return true;
    }
    const auto bIt = actionKeyBindings_.find(action);
    if (bIt != actionKeyBindings_.end()) {
        for (const std::uint32_t kc : bIt->second) {
            if (IsKeyDown(kc)) return true;
        }
    }
    return false;
}

bool InputMap::IsActionJustPressed(const std::string& action) const noexcept {
    const bool curr = IsActionPressed(action);
    const auto pIt = previousActionStates_.find(action);
    const bool prev = (pIt != previousActionStates_.end()) && pIt->second;
    return curr && !prev;
}

bool InputMap::IsActionJustReleased(const std::string& action) const noexcept {
    const bool curr = IsActionPressed(action);
    const auto pIt = previousActionStates_.find(action);
    const bool prev = (pIt != previousActionStates_.end()) && pIt->second;
    return !curr && prev;
}

PhysicsVec2 InputMap::GetAxis2D(const std::string& axisName) const noexcept {
    double x = 0.0;
    double y = 0.0;
    const auto mIt = manualAxisStates_.find(axisName);
    if (mIt != manualAxisStates_.end()) {
        x += mIt->second.x;
        y += mIt->second.y;
    }
    const auto bIt = axisBindings_.find(axisName);
    if (bIt != axisBindings_.end()) {
        for (const auto& b : bIt->second) {
            if (b.negX != 0u && IsKeyDown(b.negX)) x -= 1.0;
            if (b.posX != 0u && IsKeyDown(b.posX)) x += 1.0;
            if (b.negY != 0u && IsKeyDown(b.negY)) y -= 1.0;
            if (b.posY != 0u && IsKeyDown(b.posY)) y += 1.0;
        }
    }
    x = std::clamp(x, -1.0, 1.0);
    y = std::clamp(y, -1.0, 1.0);
    const double len = std::sqrt(x * x + y * y);
    if (len > 1.0) {
        x /= len;
        y /= len;
    }
    return PhysicsVec2{x, y};
}

void InputMap::AdvanceFrame() {
    std::map<std::string, bool> nextPrev;
    for (const auto& [action, _] : actionKeyBindings_) {
        nextPrev[action] = IsActionPressed(action);
    }
    for (const auto& [action, _] : manualActionStates_) {
        nextPrev[action] = IsActionPressed(action);
    }
    previousActionStates_ = std::move(nextPrev);
}

void InputMap::SyncToSceneRuntime(realscript::game::SceneScriptRuntime& sceneRt) const {
    for (const auto& [action, _] : actionKeyBindings_) {
        sceneRt.setInputAction(action, IsActionPressed(action));
    }
    for (const auto& [action, _] : manualActionStates_) {
        sceneRt.setInputAction(action, IsActionPressed(action));
    }
    for (const auto& [axis, _] : axisBindings_) {
        const PhysicsVec2 v = GetAxis2D(axis);
        sceneRt.setInputAxis2D(axis, realscript::game::Vec2{DoubleToFixed(v.x), DoubleToFixed(v.y)});
    }
    for (const auto& [axis, _] : manualAxisStates_) {
        const PhysicsVec2 v = GetAxis2D(axis);
        sceneRt.setInputAxis2D(axis, realscript::game::Vec2{DoubleToFixed(v.x), DoubleToFixed(v.y)});
    }
}

// ============================================================================
// EngineWorld Static Script Hooks (Zero-RTTI /GR- safe)
// ============================================================================

void EngineWorld::ScriptHookLog(std::string message) {
    if (gActiveWorld) {
        gActiveWorld->AppendConsoleLog(std::move(message), EngineLogLevel::Info);
    }
}

void EngineWorld::ScriptHookLogWarning(std::string message) {
    if (gActiveWorld) {
        gActiveWorld->AppendConsoleLog(std::move(message), EngineLogLevel::Warning);
    }
}

void EngineWorld::ScriptHookLogError(std::string message) {
    if (gActiveWorld) {
        gActiveWorld->AppendConsoleLog(std::move(message), EngineLogLevel::Error);
    }
}

double EngineWorld::ScriptHookGetDeltaTime() noexcept {
    return gActiveDeltaTime;
}

double EngineWorld::ScriptHookGetElapsedTime() noexcept {
    return gActiveWorld ? gActiveWorld->ElapsedTime() : 0.0;
}

bool EngineWorld::ScriptHookIsActionPressed(const std::string& action) noexcept {
    return gActiveWorld ? gActiveWorld->IsInputActionPressed(action) : false;
}

bool EngineWorld::ScriptHookIsActionJustPressed(const std::string& action) noexcept {
    return gActiveWorld ? gActiveWorld->IsInputActionJustPressed(action) : false;
}

bool EngineWorld::ScriptHookIsActionJustReleased(const std::string& action) noexcept {
    return gActiveWorld ? gActiveWorld->IsInputActionJustReleased(action) : false;
}

double EngineWorld::ScriptHookGetAxis2DX(const std::string& axis) noexcept {
    return gActiveWorld ? gActiveWorld->GetInputAxis2D(axis).x : 0.0;
}

double EngineWorld::ScriptHookGetAxis2DY(const std::string& axis) noexcept {
    return gActiveWorld ? gActiveWorld->GetInputAxis2D(axis).y : 0.0;
}

bool EngineWorld::ScriptHookTranslateEntity(std::int64_t docEntityId, double dx, double dy, double dz) {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || docEntityId <= 0) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(docEntityId));
    if (reid == 0) return false;
    auto tr = gActiveWorld->SceneRuntime()->getLocalTransform(reid);
    tr.position.x = tr.position.x + DoubleToFixed(dx);
    tr.position.y = tr.position.y + DoubleToFixed(dy);
    tr.position.z = tr.position.z + DoubleToFixed(dz);
    gActiveWorld->SceneRuntime()->setLocalTransform(reid, tr);

    const std::uint64_t extId = gActiveWorld->ExternalIdForRuntime(reid);
    if (auto* b2 = gActiveWorld->Physics().FindBody2D(extId)) {
        b2->position.x += dx;
        b2->position.y += dy;
    }
    if (auto* b3 = gActiveWorld->Physics().FindBody3D(extId)) {
        b3->position.x += dx;
        b3->position.y += dy;
        b3->position.z += dz;
    }
    return true;
}

bool EngineWorld::ScriptHookSetEntityPosition(std::int64_t docEntityId, double x, double y, double z) {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || docEntityId <= 0) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(docEntityId));
    if (reid == 0) return false;
    auto tr = gActiveWorld->SceneRuntime()->getLocalTransform(reid);
    tr.position.x = DoubleToFixed(x);
    tr.position.y = DoubleToFixed(y);
    tr.position.z = DoubleToFixed(z);
    gActiveWorld->SceneRuntime()->setLocalTransform(reid, tr);

    const std::uint64_t extId = gActiveWorld->ExternalIdForRuntime(reid);
    (void)gActiveWorld->Physics().SetBody2DPosition(extId, PhysicsVec2{x, y});
    (void)gActiveWorld->Physics().SetBody3DPosition(extId, PhysicsVec3{x, y, z});
    return true;
}

double EngineWorld::ScriptHookGetEntityPositionX(std::int64_t docEntityId) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || docEntityId <= 0) return 0.0;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(docEntityId));
    if (reid == 0) return 0.0;
    return FixedToDouble(gActiveWorld->SceneRuntime()->getLocalTransform(reid).position.x);
}

double EngineWorld::ScriptHookGetEntityPositionY(std::int64_t docEntityId) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || docEntityId <= 0) return 0.0;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(docEntityId));
    if (reid == 0) return 0.0;
    return FixedToDouble(gActiveWorld->SceneRuntime()->getLocalTransform(reid).position.y);
}

double EngineWorld::ScriptHookGetEntityPositionZ(std::int64_t docEntityId) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || docEntityId <= 0) return 0.0;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(docEntityId));
    if (reid == 0) return 0.0;
    return FixedToDouble(gActiveWorld->SceneRuntime()->getLocalTransform(reid).position.z);
}

std::int64_t EngineWorld::ScriptHookSpawnEntity(std::string name) {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime()) return 0;
    const auto reid = gActiveWorld->SceneRuntime()->spawnGenerationalEntity(name);
    if (reid == 0) return 0;
    const std::uint64_t extId = gActiveWorld->nextExternalEntityId_++;
    gActiveWorld->docOrFlatIdToRuntime_[extId] = reid;
    gActiveWorld->runtimeToExternalId_[reid] = extId;

    FlattenedEntity flat{};
    flat.resolved.id = extId;
    flat.resolved.name = name.empty() ? ("Entity_" + std::to_string(extId)) : std::move(name);
    flat.resolved.active = true;
    flat.documentEntityId = extId;
    gActiveWorld->runtimeToLiveIndex_[reid] = gActiveWorld->liveEntities_.size();
    gActiveWorld->liveEntities_.push_back(std::move(flat));
    return static_cast<std::int64_t>(extId);
}

bool EngineWorld::ScriptHookDestroyEntity(std::int64_t id) {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || id <= 0) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(id));
    if (reid == 0) return false;
    const std::uint64_t extId = gActiveWorld->ExternalIdForRuntime(reid);
    gActiveWorld->pendingDestroyedExternalIds_.insert(extId);
    gActiveWorld->physicsWorld_.RemoveBody2D(extId);
    gActiveWorld->physicsWorld_.RemoveBody3D(extId);
    const auto audioIt = gActiveWorld->audioSources_.find(extId);
    if (audioIt != gActiveWorld->audioSources_.end()) {
        if (audioIt->second.activeVoice != 0u) {
            gActiveWorld->audioEngine_.Stop(audioIt->second.activeVoice);
        }
        gActiveWorld->audioSources_.erase(audioIt);
    }
    const auto liveIt = gActiveWorld->runtimeToLiveIndex_.find(reid);
    if (liveIt != gActiveWorld->runtimeToLiveIndex_.end() && liveIt->second < gActiveWorld->liveEntities_.size()) {
        gActiveWorld->liveEntities_[liveIt->second].resolved.active = false;
    }
    gActiveWorld->SceneRuntime()->queueDestroyEntity(reid);
    return true;
}

bool EngineWorld::ScriptHookIsEntityAlive(std::int64_t id) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || id <= 0) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(id));
    if (reid == 0) return false;
    const std::uint64_t extId = gActiveWorld->ExternalIdForRuntime(reid);
    if (gActiveWorld->pendingDestroyedExternalIds_.find(extId) != gActiveWorld->pendingDestroyedExternalIds_.end()) {
        return false;
    }
    return gActiveWorld->SceneRuntime()->isEntityAlive(reid);
}

std::int64_t EngineWorld::ScriptHookFindEntityByName(const std::string& name) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || name.empty()) return 0;
    const auto reid = gActiveWorld->SceneRuntime()->findEntityByName(name);
    if (reid == 0) return 0;
    return static_cast<std::int64_t>(gActiveWorld->ExternalIdForRuntime(reid));
}

std::int64_t EngineWorld::ScriptHookFindEntityByUniqueName(const std::string& uniqueName) noexcept {
    if (!gActiveWorld || uniqueName.empty()) return 0;
    return static_cast<std::int64_t>(gActiveWorld->FindEntityByUniqueName(uniqueName));
}

bool EngineWorld::ScriptHookSetEntityActive(std::int64_t id, bool active) {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || id <= 0) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(id));
    if (reid == 0) return false;
    const bool ok = gActiveWorld->SceneRuntime()->setEntityActive(reid, active);
    const std::uint64_t extId = gActiveWorld->ExternalIdForRuntime(reid);
    (void)gActiveWorld->Physics().SetBody2DActive(extId, active);
    (void)gActiveWorld->Physics().SetBody3DActive(extId, active);
    const auto liveIt = gActiveWorld->runtimeToLiveIndex_.find(reid);
    if (liveIt != gActiveWorld->runtimeToLiveIndex_.end() && liveIt->second < gActiveWorld->liveEntities_.size()) {
        gActiveWorld->liveEntities_[liveIt->second].resolved.active = active;
    }
    return ok;
}

bool EngineWorld::ScriptHookIsEntityActive(std::int64_t id) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || id <= 0) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(id));
    if (reid == 0) return false;
    return gActiveWorld->SceneRuntime()->isActiveInHierarchy(reid);
}

bool EngineWorld::ScriptHookSetParent(std::int64_t childId, std::int64_t parentId) {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || childId <= 0 || parentId < 0) return false;
    const auto childReid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(childId));
    if (childReid == 0) return false;
    realscript::game::SceneEntityId parentReid = 0;
    if (parentId > 0) {
        parentReid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(parentId));
        if (parentReid == 0) return false;
    }
    return gActiveWorld->SceneRuntime()->setParent(childReid, parentReid);
}

std::int64_t EngineWorld::ScriptHookGetParent(std::int64_t id) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || id <= 0) return 0;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(id));
    if (reid == 0) return 0;
    const auto parentReid = gActiveWorld->SceneRuntime()->getParent(reid);
    if (parentReid == 0) return 0;
    return static_cast<std::int64_t>(gActiveWorld->ExternalIdForRuntime(parentReid));
}

bool EngineWorld::ScriptHookAddToGroup(std::int64_t id, const std::string& group) {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || id <= 0 || group.empty()) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(id));
    if (reid == 0) return false;
    gActiveWorld->SceneRuntime()->addEntityToGroup(reid, group);
    return true;
}

bool EngineWorld::ScriptHookIsInGroup(std::int64_t id, const std::string& group) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || id <= 0 || group.empty()) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(id));
    if (reid == 0) return false;
    return gActiveWorld->SceneRuntime()->isEntityInGroup(reid, group);
}

std::int32_t EngineWorld::ScriptHookGetGroupCount(const std::string& group) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || group.empty()) return 0;
    return static_cast<std::int32_t>(gActiveWorld->SceneRuntime()->getEntitiesInGroup(group).size());
}

double EngineWorld::ScriptHookGetEntityRotationY(std::int64_t id) noexcept {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || id <= 0) return 0.0;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(id));
    if (reid == 0) return 0.0;
    const FloatTransform3D ft = FloatTransform3D::FromDeterministic(gActiveWorld->SceneRuntime()->getLocalTransform(reid));
    return static_cast<double>(ft.rotationEulerDeg.y);
}

bool EngineWorld::ScriptHookSetEntityRotation(std::int64_t id, double rx, double ry, double rz) {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || id <= 0) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(id));
    if (reid == 0) return false;
    auto tr = gActiveWorld->SceneRuntime()->getLocalTransform(reid);
    FloatTransform3D ft = FloatTransform3D::FromDeterministic(tr);
    ft.rotationEulerDeg = {static_cast<float>(rx), static_cast<float>(ry), static_cast<float>(rz)};
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    ft.ToQuaternion(qx, qy, qz, qw);
    tr.rotation = realscript::game::Quat{
        DoubleToFixed(qx), DoubleToFixed(qy), DoubleToFixed(qz), DoubleToFixed(qw)};
    gActiveWorld->SceneRuntime()->setLocalTransform(reid, tr);
    return true;
}

bool EngineWorld::ScriptHookSetEntityScale(std::int64_t id, double sx, double sy, double sz) {
    if (!gActiveWorld || !gActiveWorld->SceneRuntime() || id <= 0) return false;
    const auto reid = gActiveWorld->LookupRuntimeEntity(static_cast<std::uint64_t>(id));
    if (reid == 0) return false;
    auto tr = gActiveWorld->SceneRuntime()->getLocalTransform(reid);
    tr.scale = realscript::game::Vec3{DoubleToFixed(sx), DoubleToFixed(sy), DoubleToFixed(sz)};
    gActiveWorld->SceneRuntime()->setLocalTransform(reid, tr);
    return true;
}

bool EngineWorld::ScriptHookSetVelocity2D(std::int64_t id, double vx, double vy) noexcept {
    if (!gActiveWorld || id <= 0) return false;
    const std::uint64_t extId = gActiveWorld->NormalizeEntityId(static_cast<std::uint64_t>(id));
    return gActiveWorld->Physics().SetBody2DVelocity(extId, PhysicsVec2{vx, vy});
}

double EngineWorld::ScriptHookGetVelocity2DX(std::int64_t id) noexcept {
    if (!gActiveWorld || id <= 0) return 0.0;
    const std::uint64_t extId = gActiveWorld->NormalizeEntityId(static_cast<std::uint64_t>(id));
    return gActiveWorld->Physics().GetBody2DVelocity(extId).x;
}

double EngineWorld::ScriptHookGetVelocity2DY(std::int64_t id) noexcept {
    if (!gActiveWorld || id <= 0) return 0.0;
    const std::uint64_t extId = gActiveWorld->NormalizeEntityId(static_cast<std::uint64_t>(id));
    return gActiveWorld->Physics().GetBody2DVelocity(extId).y;
}

bool EngineWorld::ScriptHookAddImpulse2D(std::int64_t id, double ix, double iy) noexcept {
    if (!gActiveWorld || id <= 0) return false;
    const std::uint64_t extId = gActiveWorld->NormalizeEntityId(static_cast<std::uint64_t>(id));
    return gActiveWorld->Physics().AddImpulse2D(extId, PhysicsVec2{ix, iy});
}

bool EngineWorld::ScriptHookSetVelocity3D(std::int64_t id, double vx, double vy, double vz) noexcept {
    if (!gActiveWorld || id <= 0) return false;
    const std::uint64_t extId = gActiveWorld->NormalizeEntityId(static_cast<std::uint64_t>(id));
    return gActiveWorld->Physics().SetBody3DVelocity(extId, PhysicsVec3{vx, vy, vz});
}

double EngineWorld::ScriptHookGetVelocity3DX(std::int64_t id) noexcept {
    if (!gActiveWorld || id <= 0) return 0.0;
    const std::uint64_t extId = gActiveWorld->NormalizeEntityId(static_cast<std::uint64_t>(id));
    return gActiveWorld->Physics().GetBody3DVelocity(extId).x;
}

double EngineWorld::ScriptHookGetVelocity3DY(std::int64_t id) noexcept {
    if (!gActiveWorld || id <= 0) return 0.0;
    const std::uint64_t extId = gActiveWorld->NormalizeEntityId(static_cast<std::uint64_t>(id));
    return gActiveWorld->Physics().GetBody3DVelocity(extId).y;
}

double EngineWorld::ScriptHookGetVelocity3DZ(std::int64_t id) noexcept {
    if (!gActiveWorld || id <= 0) return 0.0;
    const std::uint64_t extId = gActiveWorld->NormalizeEntityId(static_cast<std::uint64_t>(id));
    return gActiveWorld->Physics().GetBody3DVelocity(extId).z;
}

bool EngineWorld::ScriptHookAddImpulse3D(std::int64_t id, double ix, double iy, double iz) noexcept {
    if (!gActiveWorld || id <= 0) return false;
    const std::uint64_t extId = gActiveWorld->NormalizeEntityId(static_cast<std::uint64_t>(id));
    return gActiveWorld->Physics().AddImpulse3D(extId, PhysicsVec3{ix, iy, iz});
}

std::int64_t EngineWorld::ScriptHookRaycast2DHitEntity(double ox, double oy, double dx, double dy, double maxDist) noexcept {
    if (!gActiveWorld) return 0;
    const auto hit = gActiveWorld->Raycast2D(PhysicsVec2{ox, oy}, PhysicsVec2{dx, dy}, maxDist);
    return hit ? static_cast<std::int64_t>(hit->entity) : 0;
}

std::int64_t EngineWorld::ScriptHookRaycast3DHitEntity(
    double ox,
    double oy,
    double oz,
    double dx,
    double dy,
    double dz,
    double maxDist) noexcept {
    if (!gActiveWorld) return 0;
    const auto hit = gActiveWorld->Raycast3D(PhysicsVec3{ox, oy, oz}, PhysicsVec3{dx, dy, dz}, maxDist);
    return hit ? static_cast<std::int64_t>(hit->entity) : 0;
}

bool EngineWorld::ScriptHookEmitSignal(std::int64_t entityId, const std::string& signalName) {
    if (!gActiveWorld || entityId <= 0 || signalName.empty()) return false;
    return gActiveWorld->EmitSceneSignal(static_cast<std::uint64_t>(entityId), signalName) > 0u;
}

bool EngineWorld::ScriptHookConnectSignal(
    std::int64_t srcId,
    const std::string& srcComp,
    const std::string& signalName,
    std::int64_t dstId,
    const std::string& dstComp,
    const std::string& dstMethod) {
    if (!gActiveWorld || srcId <= 0 || dstId <= 0) return false;
    return gActiveWorld->ConnectSceneSignal(
        static_cast<std::uint64_t>(srcId),
        srcComp,
        signalName,
        static_cast<std::uint64_t>(dstId),
        dstComp,
        dstMethod);
}

std::int64_t EngineWorld::ScriptHookPlayAudio(const std::string& clipPath, double volume, bool loop) {
    if (!gActiveWorld || clipPath.empty()) return 0;
    return static_cast<std::int64_t>(
        gActiveWorld->Audio().Play(clipPath, static_cast<float>(volume), loop, AudioBus::SFX));
}

std::int64_t EngineWorld::ScriptHookPlayAudio3D(
    const std::string& clipPath,
    double x,
    double y,
    double z,
    double volume,
    double maxDist) {
    if (!gActiveWorld || clipPath.empty()) return 0;
    return static_cast<std::int64_t>(gActiveWorld->Audio().Play3D(
        clipPath,
        static_cast<float>(x),
        static_cast<float>(y),
        static_cast<float>(z),
        static_cast<float>(volume),
        static_cast<float>(maxDist),
        false,
        AudioBus::SFX));
}

bool EngineWorld::ScriptHookStopAudio(std::int64_t voiceId) {
    if (!gActiveWorld || voiceId <= 0) return false;
    return gActiveWorld->Audio().Stop(static_cast<AudioVoiceId>(voiceId));
}

bool EngineWorld::ScriptHookSetBusVolume(const std::string& busName, double volume) noexcept {
    if (!gActiveWorld) return false;
    return gActiveWorld->Audio().SetBusVolume(busName, static_cast<float>(volume));
}

bool EngineWorld::ScriptHookSaveSlot(const std::string& key, const std::string& val) {
    if (!gActiveWorld) return false;
    return gActiveWorld->SaveSlot(key, val);
}

std::string EngineWorld::ScriptHookLoadSlot(const std::string& key) {
    if (!gActiveWorld) return {};
    return gActiveWorld->LoadSlot(key);
}

// ============================================================================
// EngineWorld Lifecycle & Runtime Operations
// ============================================================================

EngineWorld::EngineWorld() {
    (void)audioEngine_.Initialize(44100u, /*enableHardwareOutput=*/false);
}

EngineWorld::~EngineWorld() noexcept {
    Shutdown();
}

void EngineWorld::Shutdown() noexcept {
    audioEngine_.StopAll();
    physicsWorld_.Clear();
    sceneRuntime_.reset();
    scriptRuntime_.reset();
    liveEntities_.clear();
    docOrFlatIdToRuntime_.clear();
    runtimeToExternalId_.clear();
    runtimeToLiveIndex_.clear();
    uniqueNameToExternalId_.clear();
    pendingDestroyedExternalIds_.clear();
    audioSources_.clear();
    audioListenerEntityId_ = 0u;
    dynamicSignals_.clear();
    prevSolidContacts2D_.clear();
    prevSolidContacts3D_.clear();
    elapsedTime_ = 0.0;
    frameCount_ = 0u;
    nextExternalEntityId_ = 1u;
}

void EngineWorld::AppendConsoleLog(std::string msg, EngineLogLevel level) {
    if (level == EngineLogLevel::Warning) {
        consoleLogs_.push_back("[WARN] " + msg);
    } else if (level == EngineLogLevel::Error) {
        consoleLogs_.push_back("[ERROR] " + msg);
    } else {
        consoleLogs_.push_back(msg);
    }
    structuredLogs_.push_back(EngineLogEntry{level, frameCount_, std::move(msg)});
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
    if (const auto* lv = std::get_if<realscript::runtime::LongValue>(&val)) {
        return ScenePropertyValue(lv->value);
    }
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

    if (!audioEngine_.IsInitialized()) {
        (void)audioEngine_.Initialize(44100u, /*enableHardwareOutput=*/false);
    }
    inputMap_.ClearState();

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

        std::uint64_t canonicalExtId = e.id;
        if (liveEntities_[i].documentEntityId != 0 && liveEntities_[i].prefabSubEntityId == 0) {
            canonicalExtId = liveEntities_[i].documentEntityId;
            docOrFlatIdToRuntime_[liveEntities_[i].documentEntityId] = reid;
        }
        docOrFlatIdToRuntime_[e.id] = reid;
        runtimeToExternalId_[reid] = canonicalExtId;
        if (canonicalExtId >= nextExternalEntityId_) {
            nextExternalEntityId_ = canonicalExtId + 1u;
        }
        if (e.id >= nextExternalEntityId_) {
            nextExternalEntityId_ = e.id + 1u;
        }

        if (!e.uniqueName.empty()) {
            uniqueNameToExternalId_[NormalizeUniqueNameKey(e.uniqueName)] = canonicalExtId;
        }

        sceneRuntime_->setEntityActive(reid, e.active);
        sceneRuntime_->setLocalTransform(reid, e.localTransform.ToDeterministic());

        if (e.collider2D.has_value()) {
            realscript::game::SceneCollider2D col{};
            col.halfExtents = realscript::game::Vec2{
                DoubleToFixed(e.collider2D->halfExtents.x),
                DoubleToFixed(e.collider2D->halfExtents.y)};
            col.isTrigger = e.collider2D->isTrigger;
            col.layerMask = e.collider2D->layerMask;
            col.collisionLayer = e.collider2D->layerMask;
            col.collisionMask = 0xFFFFFFFFu;
            sceneRuntime_->setEntityCollider2D(reid, col);
        }

        if (e.collider3D.has_value()) {
            realscript::game::SceneCollider3D col{};
            col.halfExtents = realscript::game::Vec3{
                DoubleToFixed(e.collider3D->halfExtents.x),
                DoubleToFixed(e.collider3D->halfExtents.y),
                DoubleToFixed(e.collider3D->halfExtents.z)};
            col.isTrigger = e.collider3D->isTrigger;
            col.layerMask = e.collider3D->layerMask;
            col.collisionLayer = e.collider3D->layerMask;
            col.collisionMask = 0xFFFFFFFFu;
            sceneRuntime_->setEntityCollider3D(reid, col);
        }
    }

    // Re-hydrate any previously persisted save slots into SceneScriptRuntime
    for (const auto& [k, v] : saveSlots_) {
        sceneRuntime_->setSaveGameSlot(k, v);
    }

    // Second pass: parent hierarchy, rigidbodies, audio listener & attach script components + initial field values
    ScopedActiveWorld activeScope(this, 0.0);
    for (std::size_t i = 0; i < liveEntities_.size(); ++i) {
        const EntityRecord& e = liveEntities_[i].resolved;
        const auto reid = flatIdToReId[e.id];
        const std::uint64_t canonicalExtId = ExternalIdForRuntime(reid);
        if (e.parentId != 0) {
            const auto pIt = flatIdToReId.find(e.parentId);
            if (pIt != flatIdToReId.end()) {
                sceneRuntime_->setParent(reid, pIt->second);
                sceneRuntime_->setLocalTransform(reid, e.localTransform.ToDeterministic());
            }
        }
        if (e.rigidBody2D.has_value()) {
            RigidBodySpec2D spec{};
            spec.bodyType = ToRigidBodyType(e.rigidBody2D->bodyType);
            spec.mass = static_cast<double>(e.rigidBody2D->mass);
            spec.gravityScale = static_cast<double>(e.rigidBody2D->gravityScale);
            spec.linearDamping = static_cast<double>(e.rigidBody2D->linearDamping);
            spec.restitution = static_cast<double>(e.rigidBody2D->restitution);
            spec.friction = static_cast<double>(e.rigidBody2D->friction);
            spec.active = e.active;
            if (e.collider2D.has_value()) {
                spec.halfExtents = {
                    static_cast<double>(e.collider2D->halfExtents.x),
                    static_cast<double>(e.collider2D->halfExtents.y)};
                spec.offset = {
                    static_cast<double>(e.collider2D->offset.x),
                    static_cast<double>(e.collider2D->offset.y)};
                spec.isTrigger = e.collider2D->isTrigger;
                spec.layer = e.collider2D->layerMask;
                spec.mask = 0xFFFFFFFFu;
            }
            (void)RegisterRigidBody2D(canonicalExtId, spec, /*useEntityTransform=*/true);
        }
        if (e.rigidBody3D.has_value()) {
            RigidBodySpec3D spec{};
            spec.bodyType = ToRigidBodyType(e.rigidBody3D->bodyType);
            spec.mass = static_cast<double>(e.rigidBody3D->mass);
            spec.gravityScale = static_cast<double>(e.rigidBody3D->gravityScale);
            spec.linearDamping = static_cast<double>(e.rigidBody3D->linearDamping);
            spec.restitution = static_cast<double>(e.rigidBody3D->restitution);
            spec.friction = static_cast<double>(e.rigidBody3D->friction);
            spec.active = e.active;
            if (e.collider3D.has_value()) {
                spec.halfExtents = {
                    static_cast<double>(e.collider3D->halfExtents.x),
                    static_cast<double>(e.collider3D->halfExtents.y),
                    static_cast<double>(e.collider3D->halfExtents.z)};
                spec.offset = {
                    static_cast<double>(e.collider3D->offset.x),
                    static_cast<double>(e.collider3D->offset.y),
                    static_cast<double>(e.collider3D->offset.z)};
                spec.isTrigger = e.collider3D->isTrigger;
                spec.layer = e.collider3D->layerMask;
                spec.mask = 0xFFFFFFFFu;
            }
            (void)RegisterRigidBody3D(canonicalExtId, spec, /*useEntityTransform=*/true);
        }
        if (e.audioListener.has_value() && e.active &&
            (e.audioListener->primary || audioListenerEntityId_ == 0u)) {
            audioListenerEntityId_ = canonicalExtId;
            ApplyListenerWorldTransform(audioEngine_, sceneRuntime_->getWorldTransform(reid));
            audioEngine_.SetBusVolume(AudioBus::Master, e.audioListener->masterVolume);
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

    // Third pass: register audio sources & scene signals (after hierarchy, listener, and all script components exist)
    for (std::size_t i = 0; i < liveEntities_.size(); ++i) {
        const EntityRecord& e = liveEntities_[i].resolved;
        const auto reid = flatIdToReId[e.id];
        const std::uint64_t canonicalExtId = ExternalIdForRuntime(reid);
        if (e.audioSource.has_value() && !e.audioSource->clipPath.empty()) {
            AudioSourceBinding src{};
            src.clipPath = e.audioSource->clipPath;
            src.volume = e.audioSource->volume;
            src.pitch = e.audioSource->pitch;
            src.maxDistance = e.audioSource->maxDistance;
            src.loop = e.audioSource->loop;
            src.spatial3D = e.audioSource->spatial3D;
            src.playOnStart = e.active && e.audioSource->playOnStart;
            src.bus = AudioBus::SFX;
            (void)RegisterAudioSource(canonicalExtId, src);
        }
        for (const auto& sig : e.signals) {
            if (sig.signalName.empty() || sig.targetEntityId == 0u || sig.targetMethod.empty()) {
                continue;
            }
            (void)ConnectSceneSignal(
                canonicalExtId,
                sig.sourceComponent,
                sig.signalName,
                sig.targetEntityId,
                sig.targetComponent,
                sig.targetMethod);
        }
    }

    if (mode == realscript::game::SceneExecutionMode::Play) {
        sceneRuntime_->start();
        SyncRuntimeTransformsToLiveEntities();
    }
    return true;
}

bool EngineWorld::RegisterRigidBody2D(
    std::uint64_t entityId,
    const RigidBodySpec2D& spec,
    bool useEntityTransform) {
    if (entityId == 0u) return false;
    const std::uint64_t extId = NormalizeEntityId(entityId);
    RigidBodySpec2D resolved = spec;

    if (sceneRuntime_) {
        const auto reid = LookupRuntimeEntity(extId);
        if (reid != 0) {
            if (useEntityTransform) {
                const auto tr = sceneRuntime_->getLocalTransform(reid);
                resolved.position = {FixedToDouble(tr.position.x), FixedToDouble(tr.position.y)};
            }
            resolved.active = sceneRuntime_->isActiveInHierarchy(reid);
            if (!sceneRuntime_->getEntityCollider2D(reid).has_value()) {
                realscript::game::SceneCollider2D col{};
                col.halfExtents = {DoubleToFixed(resolved.halfExtents.x), DoubleToFixed(resolved.halfExtents.y)};
                col.radius = DoubleToFixed(resolved.radius);
                col.isCircle = resolved.isCircle;
                col.isTrigger = resolved.isTrigger;
                col.layerMask = resolved.layer;
                col.collisionLayer = resolved.layer;
                col.collisionMask = resolved.mask;
                sceneRuntime_->setEntityCollider2D(reid, col);
            }
        }
    }
    physicsWorld_.SetBody2D(extId, resolved);
    return true;
}

bool EngineWorld::RegisterRigidBody3D(
    std::uint64_t entityId,
    const RigidBodySpec3D& spec,
    bool useEntityTransform) {
    if (entityId == 0u) return false;
    const std::uint64_t extId = NormalizeEntityId(entityId);
    RigidBodySpec3D resolved = spec;

    if (sceneRuntime_) {
        const auto reid = LookupRuntimeEntity(extId);
        if (reid != 0) {
            if (useEntityTransform) {
                const auto tr = sceneRuntime_->getLocalTransform(reid);
                resolved.position = {
                    FixedToDouble(tr.position.x),
                    FixedToDouble(tr.position.y),
                    FixedToDouble(tr.position.z)};
            }
            resolved.active = sceneRuntime_->isActiveInHierarchy(reid);
            if (!sceneRuntime_->getEntityCollider3D(reid).has_value()) {
                realscript::game::SceneCollider3D col{};
                col.halfExtents = {
                    DoubleToFixed(resolved.halfExtents.x),
                    DoubleToFixed(resolved.halfExtents.y),
                    DoubleToFixed(resolved.halfExtents.z)};
                col.radius = DoubleToFixed(resolved.radius);
                col.isSphere = resolved.isSphere;
                col.isTrigger = resolved.isTrigger;
                col.layerMask = resolved.layer;
                col.collisionLayer = resolved.layer;
                col.collisionMask = resolved.mask;
                sceneRuntime_->setEntityCollider3D(reid, col);
            }
        }
    }
    physicsWorld_.SetBody3D(extId, resolved);
    return true;
}

bool EngineWorld::RegisterAudioSource(
    std::uint64_t entityId,
    const AudioSourceBinding& spec) {
    if (entityId == 0u || spec.clipPath.empty()) return false;
    const std::uint64_t extId = NormalizeEntityId(entityId);
    AudioSourceBinding binding = spec;
    binding.activeVoice = 0u;

    if (binding.playOnStart && sceneRuntime_ &&
        sceneRuntime_->executionMode() == realscript::game::SceneExecutionMode::Play) {
        AudioPlayOptions opts{};
        opts.volume = binding.volume;
        opts.pitch = binding.pitch;
        opts.loop = binding.loop;
        opts.bus = binding.bus;
        opts.spatial = binding.spatial3D;
        opts.maxDistance = binding.maxDistance;
        const auto reid = LookupRuntimeEntity(extId);
        if (reid != 0) {
            const auto tr = sceneRuntime_->getWorldTransform(reid);
            opts.position = {
                static_cast<float>(FixedToDouble(tr.position.x)),
                static_cast<float>(FixedToDouble(tr.position.y)),
                static_cast<float>(FixedToDouble(tr.position.z))};
        }
        binding.activeVoice = audioEngine_.Play(binding.clipPath, opts);
    }

    audioSources_[extId] = std::move(binding);
    return true;
}

bool EngineWorld::ConnectSceneSignal(
    std::uint64_t srcEntityId,
    const std::string& srcComp,
    const std::string& signalName,
    std::uint64_t dstEntityId,
    const std::string& dstComp,
    const std::string& dstMethod) {
    if (!sceneRuntime_ || srcEntityId == 0u || dstEntityId == 0u || signalName.empty() || dstMethod.empty()) {
        return false;
    }
    const auto srcReid = LookupRuntimeEntity(srcEntityId);
    const auto dstReid = LookupRuntimeEntity(dstEntityId);
    if (srcReid == 0 || dstReid == 0) return false;

    // 1. Prefer strongly-typed RealScript event delegate connection when declared on source component
    if (sceneRuntime_->connectSignal(srcReid, srcComp, signalName, dstReid, dstComp, dstMethod)) {
        return true;
    }

    // 2. Fallback to dynamic named signal routing (Godot-style signals without delegate boilerplate)
    const std::uint64_t srcExt = ExternalIdForRuntime(srcReid);
    const std::uint64_t dstExt = ExternalIdForRuntime(dstReid);
    for (const auto& existing : dynamicSignals_) {
        if (existing.srcEntityId == srcExt &&
            existing.srcComp == srcComp &&
            existing.signalName == signalName &&
            existing.dstEntityId == dstExt &&
            existing.dstComp == dstComp &&
            existing.dstMethod == dstMethod) {
            return true;
        }
    }
    dynamicSignals_.push_back(DynamicSignalConnection{
        srcExt, srcComp, signalName, dstExt, dstComp, dstMethod});
    return true;
}

std::size_t EngineWorld::EmitSceneSignal(
    std::uint64_t srcEntityId,
    const std::string& signalName) {
    if (!sceneRuntime_ || srcEntityId == 0u || signalName.empty()) return 0u;
    const auto srcReid = LookupRuntimeEntity(srcEntityId);
    if (srcReid == 0) return 0u;

    std::size_t delivered = sceneRuntime_->emitSignal(srcReid, signalName);

    const std::uint64_t srcExt = ExternalIdForRuntime(srcReid);
    const auto snapshot = dynamicSignals_;
    for (const auto& conn : snapshot) {
        if (conn.srcEntityId != srcExt || conn.signalName != signalName) continue;
        const auto dstReid = LookupRuntimeEntity(conn.dstEntityId);
        if (dstReid == 0 || !sceneRuntime_->isEntityAlive(dstReid)) continue;
        const auto res = conn.dstComp.empty()
            ? sceneRuntime_->invoke(dstReid, conn.dstMethod)
            : sceneRuntime_->invokeComponent(dstReid, conn.dstComp, conn.dstMethod);
        if (res.succeeded) {
            ++delivered;
        }
    }
    return delivered;
}

void EngineWorld::SyncPhysicsPositionsToSceneRuntime() {
    if (!sceneRuntime_) return;
    for (const auto& [extId, body] : physicsWorld_.Bodies2D()) {
        if (!body.active || body.bodyType == RigidBodyType::Static) continue;
        const auto reid = LookupRuntimeEntity(extId);
        if (reid == 0 || !sceneRuntime_->isEntityAlive(reid)) continue;
        auto tr = sceneRuntime_->getLocalTransform(reid);
        tr.position.x = DoubleToFixed(body.position.x);
        tr.position.y = DoubleToFixed(body.position.y);
        sceneRuntime_->setLocalTransform(reid, tr);
    }
    for (const auto& [extId, body] : physicsWorld_.Bodies3D()) {
        if (!body.active || body.bodyType == RigidBodyType::Static) continue;
        const auto reid = LookupRuntimeEntity(extId);
        if (reid == 0 || !sceneRuntime_->isEntityAlive(reid)) continue;
        auto tr = sceneRuntime_->getLocalTransform(reid);
        tr.position.x = DoubleToFixed(body.position.x);
        tr.position.y = DoubleToFixed(body.position.y);
        tr.position.z = DoubleToFixed(body.position.z);
        sceneRuntime_->setLocalTransform(reid, tr);
    }
}

void EngineWorld::DispatchSolidPhysicsCallbacks() {
    if (!sceneRuntime_) return;

    auto dispatchCollisionPair = [&](
        std::uint64_t extA,
        std::uint64_t extB,
        const char* callbackName) {
        const auto reidA = LookupRuntimeEntity(extA);
        const auto reidB = LookupRuntimeEntity(extB);
        if (reidA == 0 || reidB == 0) return;
        (void)sceneRuntime_->dispatch(realscript::game::ScriptEvent{
            reidA, callbackName, {realscript::runtime::Value{static_cast<std::int64_t>(extB)}}});
        (void)sceneRuntime_->dispatch(realscript::game::ScriptEvent{
            reidB, callbackName, {realscript::runtime::Value{static_cast<std::int64_t>(extA)}}});
    };

    // 2D solid contacts that were cleanly separated by the rigidbody solver
    std::set<std::pair<std::uint64_t, std::uint64_t>> curr2D;
    for (const auto& c : physicsWorld_.Contacts2D()) {
        if (c.isTrigger) continue;
        const auto pair = c.entityA < c.entityB
            ? std::make_pair(c.entityA, c.entityB)
            : std::make_pair(c.entityB, c.entityA);
        const auto reidA = LookupRuntimeEntity(pair.first);
        const auto reidB = LookupRuntimeEntity(pair.second);
        const auto reidPair = reidA < reidB ? std::make_pair(reidA, reidB) : std::make_pair(reidB, reidA);
        if (sceneRuntime_->activeOverlaps2D().find(reidPair) != sceneRuntime_->activeOverlaps2D().end()) {
            continue; // Already dispatched by sceneRuntime_->stepPhysics2D()
        }
        curr2D.insert(pair);
        const bool existed = prevSolidContacts2D_.find(pair) != prevSolidContacts2D_.end();
        dispatchCollisionPair(pair.first, pair.second, existed ? "OnCollisionStay" : "OnCollisionEnter");
    }
    for (const auto& oldPair : prevSolidContacts2D_) {
        if (curr2D.find(oldPair) == curr2D.end()) {
            dispatchCollisionPair(oldPair.first, oldPair.second, "OnCollisionExit");
        }
    }
    prevSolidContacts2D_ = std::move(curr2D);

    // 3D solid contacts that were cleanly separated by the rigidbody solver
    std::set<std::pair<std::uint64_t, std::uint64_t>> curr3D;
    for (const auto& c : physicsWorld_.Contacts3D()) {
        if (c.isTrigger) continue;
        const auto pair = c.entityA < c.entityB
            ? std::make_pair(c.entityA, c.entityB)
            : std::make_pair(c.entityB, c.entityA);
        const auto reidA = LookupRuntimeEntity(pair.first);
        const auto reidB = LookupRuntimeEntity(pair.second);
        const auto reidPair = reidA < reidB ? std::make_pair(reidA, reidB) : std::make_pair(reidB, reidA);
        if (sceneRuntime_->activeOverlaps3D().find(reidPair) != sceneRuntime_->activeOverlaps3D().end()) {
            continue;
        }
        curr3D.insert(pair);
        const bool existed = prevSolidContacts3D_.find(pair) != prevSolidContacts3D_.end();
        dispatchCollisionPair(pair.first, pair.second, existed ? "OnCollisionStay3D" : "OnCollisionEnter3D");
    }
    for (const auto& oldPair : prevSolidContacts3D_) {
        if (curr3D.find(oldPair) == curr3D.end()) {
            dispatchCollisionPair(oldPair.first, oldPair.second, "OnCollisionExit3D");
        }
    }
    prevSolidContacts3D_ = std::move(curr3D);
}

void EngineWorld::SyncAudioSourcesAndListener() {
    if (!sceneRuntime_) return;
    if (audioListenerEntityId_ != 0u) {
        const auto listenerReid = LookupRuntimeEntity(audioListenerEntityId_);
        if (listenerReid != 0 && sceneRuntime_->isEntityAlive(listenerReid)) {
            ApplyListenerWorldTransform(audioEngine_, sceneRuntime_->getWorldTransform(listenerReid));
        }
    }
    for (auto& [extId, src] : audioSources_) {
        if (src.activeVoice == 0u || !src.spatial3D) continue;
        if (!audioEngine_.IsVoicePlaying(src.activeVoice)) {
            src.activeVoice = 0u;
            continue;
        }
        const auto reid = LookupRuntimeEntity(extId);
        if (reid == 0 || !sceneRuntime_->isEntityAlive(reid)) continue;
        const auto tr = sceneRuntime_->getWorldTransform(reid);
        audioEngine_.SetVoicePosition(src.activeVoice, AudioVec3{
            static_cast<float>(FixedToDouble(tr.position.x)),
            static_cast<float>(FixedToDouble(tr.position.y)),
            static_cast<float>(FixedToDouble(tr.position.z))});
    }
}

void EngineWorld::StepPlayFrame(double deltaTime) {
    if (!sceneRuntime_) return;
    ++frameCount_;
    lastDeltaTime_ = deltaTime;
    if (std::isfinite(deltaTime) && deltaTime > 0.0) {
        elapsedTime_ += deltaTime;
    }

    ScopedActiveWorld scope(this, deltaTime);

    // 1. Push InputMap actions/axes into SceneScriptRuntime
    inputMap_.SyncToSceneRuntime(*sceneRuntime_);

    // 2. Step deterministic 2D & 3D RigidBody physics (sub-stepped for stability on large dt)
    if (std::isfinite(deltaTime) && deltaTime > 0.0 &&
        (!physicsWorld_.Bodies2D().empty() || !physicsWorld_.Bodies3D().empty())) {
        std::uint32_t subSteps = 1u;
        if (deltaTime > fixedPhysicsMaxSubStep_ + 1e-6) {
            subSteps = static_cast<std::uint32_t>(std::ceil(deltaTime / fixedPhysicsMaxSubStep_));
            if (subSteps > 8u) subSteps = 8u;
        }
        const double subDt = deltaTime / static_cast<double>(subSteps);
        for (std::uint32_t s = 0; s < subSteps; ++s) {
            physicsWorld_.Step(subDt);
        }
        SyncPhysicsPositionsToSceneRuntime();
    }

    // 3. Scene collider overlap/trigger dispatch & rigidbody solid contact callbacks
    sceneRuntime_->stepPhysics2D();
    sceneRuntime_->stepPhysics3D();
    DispatchSolidPhysicsCallbacks();

    // 4. Script lifecycle callbacks
    sceneRuntime_->fixedUpdate(deltaTime);
    sceneRuntime_->update(deltaTime);
    sceneRuntime_->lateUpdate(deltaTime);
    sceneRuntime_->flushEvents();
    sceneRuntime_->flushDestroyedEntities();
    pendingDestroyedExternalIds_.clear();

    // 5. Update 3D spatial audio sources & advance input edge state
    SyncAudioSourcesAndListener();
    sceneRuntime_->advanceInputTick();
    inputMap_.AdvanceFrame();

    SyncRuntimeTransformsToLiveEntities();
}

bool EngineWorld::RestorePhysicsState(const std::vector<std::uint8_t>& bytes) {
    if (!physicsWorld_.RestoreState(bytes)) return false;
    SyncPhysicsPositionsToSceneRuntime();
    SyncRuntimeTransformsToLiveEntities();
    return true;
}

void EngineWorld::SyncFromRestoredSnapshot() {
    if (!sceneRuntime_) return;
    const auto reids = sceneRuntime_->entities();
    if (reids.size() == liveEntities_.size()) {
        docOrFlatIdToRuntime_.clear();
        runtimeToExternalId_.clear();
        runtimeToLiveIndex_.clear();
        for (std::size_t i = 0; i < reids.size(); ++i) {
            const auto reid = reids[i];
            runtimeToLiveIndex_[reid] = i;
            std::uint64_t canonicalExtId = liveEntities_[i].resolved.id;
            if (liveEntities_[i].documentEntityId != 0 && liveEntities_[i].prefabSubEntityId == 0) {
                canonicalExtId = liveEntities_[i].documentEntityId;
                docOrFlatIdToRuntime_[liveEntities_[i].documentEntityId] = reid;
            }
            docOrFlatIdToRuntime_[liveEntities_[i].resolved.id] = reid;
            runtimeToExternalId_[reid] = canonicalExtId;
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
    if (const auto* ref = std::get_if<realscript::runtime::ObjectRef>(&*valOpt);
        ref && ref->valid() && ref->kind == realscript::runtime::ObjectKind::String && scriptRuntime_->heap()) {
        if (const auto sv = scriptRuntime_->heap()->stringView(*ref)) {
            outValue = ScenePropertyValue(std::string(sv->data(), sv->size()));
            return true;
        }
    }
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
    const std::uint64_t extId = ExternalIdForRuntime(reid);
    (void)physicsWorld_.SetBody2DPosition(extId, PhysicsVec2{liveRec.localTransform.position.x, liveRec.localTransform.position.y});
    (void)physicsWorld_.SetBody3DPosition(extId, PhysicsVec3{
        liveRec.localTransform.position.x,
        liveRec.localTransform.position.y,
        liveRec.localTransform.position.z});
    return true;
}

void EngineWorld::BindInputKey(const std::string& action, std::uint32_t keyCode) {
    inputMap_.BindKey(action, keyCode);
}

void EngineWorld::FeedKeyState(std::uint32_t keyCode, bool down) {
    inputMap_.FeedKeyState(keyCode, down);
    if (sceneRuntime_) {
        inputMap_.SyncToSceneRuntime(*sceneRuntime_);
    }
}

void EngineWorld::SetInputAction(const std::string& action, bool pressed) {
    inputMap_.SetActionOverride(action, pressed);
    if (sceneRuntime_) {
        sceneRuntime_->setInputAction(action, inputMap_.IsActionPressed(action));
    }
}

void EngineWorld::SetInputAxis2D(const std::string& axisName, double x, double y) {
    inputMap_.SetAxis2DOverride(axisName, PhysicsVec2{x, y});
    if (sceneRuntime_) {
        const PhysicsVec2 v = inputMap_.GetAxis2D(axisName);
        sceneRuntime_->setInputAxis2D(axisName, realscript::game::Vec2{DoubleToFixed(v.x), DoubleToFixed(v.y)});
    }
}

bool EngineWorld::IsInputActionPressed(const std::string& action) const noexcept {
    if (inputMap_.IsActionPressed(action)) return true;
    return sceneRuntime_ ? sceneRuntime_->isInputActionPressed(action) : false;
}

bool EngineWorld::IsInputActionJustPressed(const std::string& action) const noexcept {
    if (inputMap_.IsActionJustPressed(action)) return true;
    return sceneRuntime_ ? sceneRuntime_->isInputActionJustPressed(action) : false;
}

bool EngineWorld::IsInputActionJustReleased(const std::string& action) const noexcept {
    if (inputMap_.IsActionJustReleased(action)) return true;
    return sceneRuntime_ ? sceneRuntime_->isInputActionJustReleased(action) : false;
}

PhysicsVec2 EngineWorld::GetInputAxis2D(const std::string& axisName) const noexcept {
    const PhysicsVec2 v = inputMap_.GetAxis2D(axisName);
    if (v.x != 0.0 || v.y != 0.0 || !sceneRuntime_) return v;
    const auto sv = sceneRuntime_->getInputAxis2D(axisName);
    return PhysicsVec2{FixedToDouble(sv.x), FixedToDouble(sv.y)};
}

std::optional<PhysicsRaycastHit2D> EngineWorld::Raycast2D(
    PhysicsVec2 origin,
    PhysicsVec2 direction,
    double maxDistance,
    std::uint32_t layerMask) const {
    auto best = physicsWorld_.Raycast2D(origin, direction, maxDistance, layerMask, nullptr);
    if (sceneRuntime_) {
        const double dLen = std::sqrt(direction.x * direction.x + direction.y * direction.y);
        if (dLen > 1e-9 && maxDistance >= 0.0) {
            const auto sceneHit = sceneRuntime_->raycast2D(
                realscript::game::Vec2{DoubleToFixed(origin.x), DoubleToFixed(origin.y)},
                realscript::game::Vec2{DoubleToFixed(direction.x / dLen), DoubleToFixed(direction.y / dLen)},
                DoubleToFixed(maxDistance),
                layerMask);
            if (sceneHit.has_value()) {
                PhysicsRaycastHit2D converted{};
                converted.entity = ExternalIdForRuntime(sceneHit->entity);
                converted.point = {FixedToDouble(sceneHit->point.x), FixedToDouble(sceneHit->point.y)};
                converted.normal = {FixedToDouble(sceneHit->normal.x), FixedToDouble(sceneHit->normal.y)};
                converted.distance = FixedToDouble(sceneHit->distance);
                if (!best.has_value() || converted.distance < best->distance - 1e-6) {
                    best = converted;
                }
            }
        }
    }
    return best;
}

std::optional<PhysicsRaycastHit3D> EngineWorld::Raycast3D(
    PhysicsVec3 origin,
    PhysicsVec3 direction,
    double maxDistance,
    std::uint32_t layerMask) const {
    auto best = physicsWorld_.Raycast3D(origin, direction, maxDistance, layerMask, nullptr);
    if (sceneRuntime_) {
        const double dLen = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
        if (dLen > 1e-9 && maxDistance >= 0.0) {
            const auto sceneHit = sceneRuntime_->raycast3D(
                realscript::game::Vec3{DoubleToFixed(origin.x), DoubleToFixed(origin.y), DoubleToFixed(origin.z)},
                realscript::game::Vec3{
                    DoubleToFixed(direction.x / dLen),
                    DoubleToFixed(direction.y / dLen),
                    DoubleToFixed(direction.z / dLen)},
                DoubleToFixed(maxDistance),
                layerMask);
            if (sceneHit.has_value()) {
                PhysicsRaycastHit3D converted{};
                converted.entity = ExternalIdForRuntime(sceneHit->entity);
                converted.point = {
                    FixedToDouble(sceneHit->point.x),
                    FixedToDouble(sceneHit->point.y),
                    FixedToDouble(sceneHit->point.z)};
                converted.normal = {
                    FixedToDouble(sceneHit->normal.x),
                    FixedToDouble(sceneHit->normal.y),
                    FixedToDouble(sceneHit->normal.z)};
                converted.distance = FixedToDouble(sceneHit->distance);
                if (!best.has_value() || converted.distance < best->distance - 1e-6) {
                    best = converted;
                }
            }
        }
    }
    return best;
}

bool EngineWorld::SaveSlot(const std::string& key, const std::string& value) {
    if (key.empty()) return false;
    saveSlots_[key] = value;
    if (sceneRuntime_) {
        sceneRuntime_->setSaveGameSlot(key, value);
    }
    return true;
}

std::string EngineWorld::LoadSlot(const std::string& key) const {
    if (key.empty()) return {};
    if (sceneRuntime_) {
        if (const auto s = sceneRuntime_->getSaveGameSlot(key)) {
            return *s;
        }
    }
    const auto it = saveSlots_.find(key);
    return it != saveSlots_.end() ? it->second : std::string{};
}

realscript::game::SceneEntityId EngineWorld::LookupRuntimeEntity(std::uint64_t documentEntityId) const noexcept {
    const auto it = docOrFlatIdToRuntime_.find(documentEntityId);
    if (it != docOrFlatIdToRuntime_.end()) return it->second;
    if (sceneRuntime_ && sceneRuntime_->isEntityAlive(documentEntityId)) {
        return documentEntityId;
    }
    return 0;
}

std::uint64_t EngineWorld::ExternalIdForRuntime(realscript::game::SceneEntityId runtimeEntityId) const noexcept {
    const auto it = runtimeToExternalId_.find(runtimeEntityId);
    return it != runtimeToExternalId_.end() ? it->second : runtimeEntityId;
}

std::uint64_t EngineWorld::NormalizeEntityId(std::uint64_t anyEntityId) const noexcept {
    const auto rtIt = runtimeToExternalId_.find(anyEntityId);
    if (rtIt != runtimeToExternalId_.end()) return rtIt->second;
    return anyEntityId;
}

std::uint64_t EngineWorld::FindEntityByUniqueName(std::string_view uniqueName) const noexcept {
    const std::string key = NormalizeUniqueNameKey(uniqueName);
    const auto it = uniqueNameToExternalId_.find(key);
    return it != uniqueNameToExternalId_.end() ? it->second : 0u;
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
