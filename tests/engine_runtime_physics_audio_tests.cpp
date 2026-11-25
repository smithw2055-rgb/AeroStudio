#include "aero_engine/audio/AudioEngine.hpp"
#include "aero_engine/physics/DeterministicPhysics.hpp"
#include "aero_engine/runtime/EngineWorld.hpp"
#include "aero_engine/world/SceneDocument.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

// Compile-time enforcement that /GR- (zero RTTI) is active on this engine test target!
#if defined(_CPPRTTI) || defined(__GXX_RTTI)
#error "engine_runtime_physics_audio_tests MUST compile with /GR- (-fno-rtti)!"
#endif

namespace {

int gFailures = 0;

void CheckImpl(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] %s:%d: %s\n", file, line, expr);
        ++gFailures;
    }
}

#define CHECK(expr) CheckImpl((expr), #expr, __FILE__, __LINE__)

double ComputeChannelRms(const std::vector<float>& stereo, std::size_t channel) {
    double sumSq = 0.0;
    const std::size_t frames = stereo.size() / 2u;
    for (std::size_t i = 0; i < frames; ++i) {
        const double s = static_cast<double>(stereo[i * 2u + channel]);
        sumSq += s * s;
    }
    return frames > 0u ? std::sqrt(sumSq / static_cast<double>(frames)) : 0.0;
}

void TestDeterministicPhysics2DAnd3D() {
    using namespace aero_engine;

    DeterministicPhysicsWorld phys;
    phys.SetGravity2D({0.0, -9.81});
    phys.SetGravity3D({0.0, -9.81, 0.0});

    // 1. 2D floor (y=0, halfExtents={10, 0.5}, top=0.5) + falling bouncy circle (y=2.5, r=0.5)
    RigidBodySpec2D floor2D{};
    floor2D.bodyType = RigidBodyType::Static;
    floor2D.position = {0.0, 0.0};
    floor2D.halfExtents = {10.0, 0.5};
    floor2D.restitution = 0.2;
    phys.SetBody2D(1u, floor2D);

    RigidBodySpec2D ball2D{};
    ball2D.bodyType = RigidBodyType::Dynamic;
    ball2D.mass = 2.0;
    ball2D.linearDamping = 0.0;
    ball2D.restitution = 0.8;
    ball2D.position = {0.0, 2.5};
    ball2D.radius = 0.5;
    ball2D.isCircle = true;
    phys.SetBody2D(2u, ball2D);

    // 2. 3D floor (y=0, halfExtents={10, 0.5, 10}, top=0.5) + falling bouncy sphere (y=2.5, r=0.5)
    RigidBodySpec3D floor3D{};
    floor3D.bodyType = RigidBodyType::Static;
    floor3D.position = {0.0, 0.0, 0.0};
    floor3D.halfExtents = {10.0, 0.5, 10.0};
    floor3D.restitution = 0.2;
    phys.SetBody3D(10u, floor3D);

    RigidBodySpec3D sphere3D{};
    sphere3D.bodyType = RigidBodyType::Dynamic;
    sphere3D.mass = 1.5;
    sphere3D.linearDamping = 0.0;
    sphere3D.restitution = 0.8;
    sphere3D.position = {0.0, 2.5, 0.0};
    sphere3D.radius = 0.5;
    sphere3D.isSphere = true;
    phys.SetBody3D(11u, sphere3D);

    bool saw2DBounce = false;
    bool saw3DBounce = false;
    double minBall2DY = 1e9;
    double minSphere3DY = 1e9;

    const double dt = 1.0 / 60.0;
    for (int i = 0; i < 60; ++i) {
        phys.Step(dt);
        const auto* b2 = phys.FindBody2D(2u);
        const auto* b3 = phys.FindBody3D(11u);
        CHECK(b2 != nullptr && b3 != nullptr);
        if (b2->position.y < minBall2DY) minBall2DY = b2->position.y;
        if (b3->position.y < minSphere3DY) minSphere3DY = b3->position.y;
        if (!phys.Contacts2D().empty() && b2->velocity.y > 1.0) saw2DBounce = true;
        if (!phys.Contacts3D().empty() && b3->velocity.y > 1.0) saw3DBounce = true;
    }

    CHECK(saw2DBounce);
    CHECK(saw3DBounce);
    CHECK(minBall2DY >= 0.99);   // Never sinks into floor (floorTop 0.5 + radius 0.5 = 1.0)
    CHECK(minSphere3DY >= 0.99);

    // 3. Impulse application & dynamic-vs-dynamic 2D/3D momentum transfer
    RigidBodySpec2D dynA{};
    dynA.bodyType = RigidBodyType::Dynamic;
    dynA.mass = 1.0;
    dynA.gravityScale = 0.0;
    dynA.linearDamping = 0.0;
    dynA.restitution = 1.0;
    dynA.position = {-2.0, 10.0};
    dynA.halfExtents = {0.5, 0.5};
    phys.SetBody2D(20u, dynA);

    RigidBodySpec2D dynB = dynA;
    dynB.position = {0.0, 10.0};
    phys.SetBody2D(21u, dynB);

    CHECK(phys.AddImpulse2D(20u, {10.0, 0.0}));
    for (int i = 0; i < 20; ++i) {
        phys.Step(dt);
    }
    // Equal-mass elastic collision transfers velocity from A to B
    CHECK(phys.GetBody2DVelocity(21u).x > 9.0);
    CHECK(std::fabs(phys.GetBody2DVelocity(20u).x) < 1.0);

    // 4. Trigger volume detects contact without altering velocity
    RigidBodySpec2D trig{};
    trig.bodyType = RigidBodyType::Static;
    trig.position = {20.0, 20.0};
    trig.halfExtents = {1.0, 1.0};
    trig.isTrigger = true;
    phys.SetBody2D(30u, trig);

    RigidBodySpec2D passThrough{};
    passThrough.bodyType = RigidBodyType::Dynamic;
    passThrough.gravityScale = 0.0;
    passThrough.linearDamping = 0.0;
    passThrough.position = {20.0, 20.0};
    passThrough.velocity = {5.0, 0.0};
    passThrough.halfExtents = {0.5, 0.5};
    phys.SetBody2D(31u, passThrough);

    phys.Step(dt);
    bool sawTriggerContact = false;
    for (const auto& c : phys.Contacts2D()) {
        if (c.entityA == 30u && c.entityB == 31u && c.isTrigger) {
            sawTriggerContact = true;
        }
    }
    CHECK(sawTriggerContact);
    CHECK(std::fabs(phys.GetBody2DVelocity(31u).x - 5.0) < 1e-6);

    // 5. Deterministic Binary CaptureState / RestoreState + StateHash exact match (RSBS rewind)
    const std::vector<std::uint8_t> snap = phys.CaptureState();
    const std::uint64_t hashAtSnap = phys.StateHash();
    CHECK(!snap.empty());

    for (int i = 0; i < 30; ++i) {
        phys.Step(dt);
    }
    const std::uint64_t hashAfter30 = phys.StateHash();
    CHECK(hashAfter30 != hashAtSnap);

    // Corrupt snapshot must fail safely without mutating state
    std::vector<std::uint8_t> badSnap(snap.begin(), snap.begin() + 12);
    CHECK(!phys.RestoreState(badSnap));
    CHECK(phys.StateHash() == hashAfter30);

    // Exact restore + replay produces bit-for-bit identical StateHash!
    CHECK(phys.RestoreState(snap));
    CHECK(phys.StateHash() == hashAtSnap);
    for (int i = 0; i < 30; ++i) {
        phys.Step(dt);
    }
    CHECK(phys.StateHash() == hashAfter30);
}

void TestRaycastsAndOverlaps() {
    using namespace aero_engine;

    DeterministicPhysicsWorld phys;

    RigidBodySpec2D boxA{};
    boxA.bodyType = RigidBodyType::Static;
    boxA.position = {5.0, 0.0};
    boxA.halfExtents = {1.0, 1.0};
    boxA.layer = 1u;
    phys.SetBody2D(101u, boxA);

    RigidBodySpec2D circleB{};
    circleB.bodyType = RigidBodyType::Static;
    circleB.position = {10.0, 0.0};
    circleB.radius = 1.0;
    circleB.isCircle = true;
    circleB.layer = 2u;
    phys.SetBody2D(102u, circleB);

    const auto hitAll2D = phys.Raycast2D({0.0, 0.0}, {1.0, 0.0}, 20.0);
    CHECK(hitAll2D.has_value());
    if (hitAll2D) {
        CHECK(hitAll2D->entity == 101u);
        CHECK(std::fabs(hitAll2D->distance - 4.0) < 1e-6);
        CHECK(std::fabs(hitAll2D->normal.x - (-1.0)) < 1e-6);
    }

    // Layer mask 2u skips entity 101 (layer 1) and hits circle 102 (layer 2) at distance 9.0
    const auto hitLayer2 = phys.Raycast2D({0.0, 0.0}, {1.0, 0.0}, 20.0, 2u);
    CHECK(hitLayer2.has_value());
    if (hitLayer2) {
        CHECK(hitLayer2->entity == 102u);
        CHECK(std::fabs(hitLayer2->distance - 9.0) < 1e-6);
    }

    const auto ovBox2D = phys.OverlapBox2D({5.5, 0.0}, {1.0, 1.0});
    CHECK(ovBox2D.size() == 1u && ovBox2D[0] == 101u);

    // 3D Raycast & OverlapSphere3D
    RigidBodySpec3D box3D{};
    box3D.bodyType = RigidBodyType::Static;
    box3D.position = {0.0, 0.0, -8.0};
    box3D.halfExtents = {1.0, 1.0, 1.0};
    box3D.layer = 1u;
    phys.SetBody3D(201u, box3D);

    RigidBodySpec3D sph3D{};
    sph3D.bodyType = RigidBodyType::Static;
    sph3D.position = {0.0, 0.0, -4.0};
    sph3D.radius = 1.0;
    sph3D.isSphere = true;
    sph3D.layer = 1u;
    phys.SetBody3D(202u, sph3D);

    const auto hit3D = phys.Raycast3D({0.0, 0.0, 0.0}, {0.0, 0.0, -1.0}, 15.0);
    CHECK(hit3D.has_value());
    if (hit3D) {
        CHECK(hit3D->entity == 202u);
        CHECK(std::fabs(hit3D->distance - 3.0) < 1e-6);
        CHECK(std::fabs(hit3D->normal.z - 1.0) < 1e-6);
    }

    const auto ovSph = phys.OverlapSphere3D({0.0, 0.0, -5.0}, 2.5);
    CHECK(ovSph.size() == 2u);
}

void TestWavLoaderSpatial3DAndAudioBuses() {
    using namespace aero_engine;

    AudioEngine audio;
    CHECK(audio.Initialize(44100u, /*enableHardwareOutput=*/false));
    CHECK(!audio.IsHardwareOutputActive());

    // 1. Encode a 16-bit mono WAV in memory + test LoadWavFromMemory AND LoadWavFile
    const std::size_t kClipFrames = 2048u;
    std::vector<float> monoWave(kClipFrames);
    for (std::size_t i = 0; i < kClipFrames; ++i) {
        monoWave[i] = 0.8f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / 44100.0f);
    }
    const std::vector<std::uint8_t> wav16 = AudioEngine::EncodeWavPcm16(monoWave.data(), kClipFrames, 1u, 44100u);
    CHECK(wav16.size() == 44u + kClipFrames * 2u);

    std::string err;
    CHECK(audio.LoadWavFromMemory(wav16.data(), wav16.size(), "mem_sine16", &err));
    CHECK(err.empty());
    const AudioClip* c16 = audio.FindClip("mem_sine16");
    CHECK(c16 != nullptr && c16->channels == 1u && c16->sampleRate == 44100u && c16->FrameCount() == kClipFrames);

    // 2. Test 8-bit PCM WAV with an unknown JUNK chunk between fmt and data
    std::vector<std::uint8_t> wav8;
    const auto pushTag = [&](const char* s) { wav8.insert(wav8.end(), s, s + 4); };
    const auto pushU16 = [&](std::uint16_t v) {
        wav8.push_back(static_cast<std::uint8_t>(v & 0xFFu));
        wav8.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    };
    const auto pushU32 = [&](std::uint32_t v) {
        wav8.push_back(static_cast<std::uint8_t>(v & 0xFFu));
        wav8.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
        wav8.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
        wav8.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
    };
    const std::uint32_t dataLen8 = 256u;
    pushTag("RIFF");
    pushU32(4u + 24u + 12u + 8u + dataLen8);
    pushTag("WAVE");
    pushTag("fmt ");
    pushU32(16u);
    pushU16(1u); // PCM
    pushU16(1u); // Mono
    pushU32(22050u);
    pushU32(22050u);
    pushU16(1u);
    pushU16(8u); // 8-bit unsigned PCM
    pushTag("JUNK");
    pushU32(4u);
    pushU32(0x12345678u);
    pushTag("data");
    pushU32(dataLen8);
    for (std::uint32_t i = 0; i < dataLen8; ++i) {
        wav8.push_back(static_cast<std::uint8_t>((i & 1u) ? 200u : 56u));
    }
    CHECK(audio.LoadWavFromMemory(wav8.data(), wav8.size(), "mem_pcm8", &err));
    const AudioClip* c8 = audio.FindClip("mem_pcm8");
    CHECK(c8 != nullptr && c8->sampleRate == 22050u && c8->FrameCount() == dataLen8);

    // 3. Disk WAV load roundtrip
    std::error_code ec;
    const auto tmpWav = std::filesystem::temp_directory_path(ec) / "aero_audio_test_sine.wav";
    {
        std::ofstream f(tmpWav, std::ios::binary);
        f.write(reinterpret_cast<const char*>(wav16.data()), static_cast<std::streamsize>(wav16.size()));
    }
    CHECK(audio.LoadWavFile(tmpWav, "disk_sine16", &err));
    CHECK(audio.HasClip("disk_sine16"));
    std::filesystem::remove(tmpWav, ec);

    // 4. 3D Spatial Stereo Panning & Distance Attenuation
    audio.SetListenerTransform({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f});

    // Source to the RIGHT (+5, 0, 0) -> Right channel strongly dominates Left channel
    const AudioVoiceId rightVoice = audio.Play3D("mem_sine16", 5.0f, 0.0f, 0.0f, 1.0f, 20.0f, true, AudioBus::SFX);
    CHECK(rightVoice != 0u && audio.IsVoicePlaying(rightVoice));
    std::vector<float> mixBuf(512u * 2u, 0.0f);
    audio.MixBlock(mixBuf.data(), 512u);
    const double rLeft = ComputeChannelRms(mixBuf, 0u);
    const double rRight = ComputeChannelRms(mixBuf, 1u);
    CHECK(rRight > 0.2);
    CHECK(rRight > rLeft * 10.0);
    CHECK(audio.Stop(rightVoice));

    // Source to the LEFT (-5, 0, 0) -> Left channel strongly dominates Right channel
    const AudioVoiceId leftVoice = audio.Play3D("mem_sine16", -5.0f, 0.0f, 0.0f, 1.0f, 20.0f, true, AudioBus::SFX);
    audio.MixBlock(mixBuf.data(), 512u);
    const double lLeft = ComputeChannelRms(mixBuf, 0u);
    const double lRight = ComputeChannelRms(mixBuf, 1u);
    CHECK(lLeft > 0.2);
    CHECK(lLeft > lRight * 10.0);
    CHECK(audio.Stop(leftVoice));

    // Source beyond maxDistance (30 > 20) -> fully attenuated to silence
    const AudioVoiceId farVoice = audio.Play3D("mem_sine16", 30.0f, 0.0f, 0.0f, 1.0f, 20.0f, true, AudioBus::SFX);
    audio.MixBlock(mixBuf.data(), 512u);
    CHECK(ComputeChannelRms(mixBuf, 0u) < 1e-6);
    CHECK(ComputeChannelRms(mixBuf, 1u) < 1e-6);
    CHECK(audio.Stop(farVoice));

    // 5. Bus Volume Attenuation (Master, BGM, SFX)
    const AudioVoiceId sfxVoice = audio.Play("mem_sine16", 1.0f, true, AudioBus::SFX);
    audio.MixBlock(mixBuf.data(), 512u);
    const double rmsFull = ComputeChannelRms(mixBuf, 0u);
    CHECK(rmsFull > 0.4);

    CHECK(audio.SetBusVolume("SFX", 0.25f));
    audio.MixBlock(mixBuf.data(), 512u);
    const double rmsQuarter = ComputeChannelRms(mixBuf, 0u);
    CHECK(std::fabs(rmsQuarter - rmsFull * 0.25) < 0.03);

    CHECK(audio.SetBusVolume("Master", 0.0f));
    audio.MixBlock(mixBuf.data(), 512u);
    CHECK(ComputeChannelRms(mixBuf, 0u) < 1e-6);
    CHECK(audio.Stop(sfxVoice));
    CHECK(audio.ActiveVoiceCount() == 0u);
}

void TestInputMapActionsAxesAndEdges() {
    using namespace aero_engine;

    InputMap input;

    // Default WASD -> "Move" Axis2D
    input.FeedKeyState('D', true);
    CHECK(std::fabs(input.GetAxis2D("Move").x - 1.0) < 1e-6);
    CHECK(std::fabs(input.GetAxis2D("Move").y - 0.0) < 1e-6);

    input.FeedKeyState('W', true);
    const PhysicsVec2 diag = input.GetAxis2D("Move");
    CHECK(std::fabs(diag.x - 0.70710678) < 1e-4);
    CHECK(std::fabs(diag.y - 0.70710678) < 1e-4);

    input.FeedKeyState('D', false);
    input.FeedKeyState('W', false);
    CHECK(std::fabs(input.GetAxis2D("Move").x) < 1e-6);
    CHECK(std::fabs(input.GetAxis2D("Move").y) < 1e-6);

    // Arrow key mapping
    input.FeedKeyState(InputKey::Left, true);
    CHECK(std::fabs(input.GetAxis2D("Move").x - (-1.0)) < 1e-6);
    input.FeedKeyState(InputKey::Left, false);

    // Space -> "Jump" JustPressed / Held / JustReleased lifecycle
    CHECK(!input.IsActionPressed("Jump"));
    CHECK(!input.IsActionJustPressed("Jump"));
    CHECK(!input.IsActionJustReleased("Jump"));

    input.FeedKeyState(InputKey::Space, true);
    CHECK(input.IsActionPressed("Jump"));
    CHECK(input.IsActionJustPressed("Jump"));
    CHECK(!input.IsActionJustReleased("Jump"));

    input.AdvanceFrame();
    CHECK(input.IsActionPressed("Jump"));
    CHECK(!input.IsActionJustPressed("Jump"));
    CHECK(!input.IsActionJustReleased("Jump"));

    input.FeedKeyState(InputKey::Space, false);
    CHECK(!input.IsActionPressed("Jump"));
    CHECK(!input.IsActionJustPressed("Jump"));
    CHECK(input.IsActionJustReleased("Jump"));

    input.AdvanceFrame();
    CHECK(!input.IsActionPressed("Jump"));
    CHECK(!input.IsActionJustPressed("Jump"));
    CHECK(!input.IsActionJustReleased("Jump"));

    // Custom key binding + case-insensitive key feed + AeroGUI2 key code conversion
    input.BindKey("Dash", 'E');
    input.FeedKeyState('e', true);
    CHECK(input.IsActionPressed("Dash"));
    CHECK(input.IsActionJustPressed("Dash"));
    CHECK(InputMap::FromAeroKeyCode(3u) == InputKey::Space);
    CHECK(InputMap::FromAeroKeyCode(37u) == InputKey::W);
}

// Helper to build a verified RealScript bytecode ProgramImage under /GR- (no compiler needed!)
struct BytecodeBuilder {
    realscript::bytecode::Module mod;
    std::uint64_t nextSymId = 50000u;

    explicit BytecodeBuilder(std::string modName) {
        mod.version = {0, 7};
        mod.name = std::move(modName);
    }

    std::uint32_t AddExternRef(
        const std::string& fullName,
        realscript::semantic::PrimitiveType retType,
        std::vector<realscript::semantic::PrimitiveType> paramTypes) {
        realscript::bytecode::FunctionReference ref{};
        ref.symbolId = nextSymId++;
        ref.name = fullName;
        ref.returnType = retType;
        ref.returnTypeId = 0u;
        ref.parameterTypes = std::move(paramTypes);
        ref.parameterTypeIds.assign(ref.parameterTypes.size(), 0u);
        const std::uint32_t idx = static_cast<std::uint32_t>(mod.functionReferences.size());
        mod.functionReferences.push_back(std::move(ref));
        return idx;
    }
};

struct FnEmitter {
    realscript::bytecode::Function fn;
    realscript::bytecode::BasicBlock blk;

    FnEmitter(
        std::uint64_t symId,
        std::string name,
        realscript::semantic::PrimitiveType retType,
        std::vector<realscript::semantic::PrimitiveType> pTypes,
        std::vector<realscript::semantic::SymbolId> pTypeIds) {
        fn.symbolId = symId;
        fn.name = std::move(name);
        fn.returnType = retType;
        fn.returnTypeId = 0u;
        fn.parameterTypes = std::move(pTypes);
        fn.parameterTypeIds = std::move(pTypeIds);
        blk.id = 0u;
    }

    realscript::bytecode::Register AllocReg(
        realscript::semantic::PrimitiveType t,
        realscript::semantic::SymbolId tid = 0u) {
        const auto r = static_cast<realscript::bytecode::Register>(fn.registerTypes.size());
        fn.registerTypes.push_back(t);
        fn.registerTypeIds.push_back(tid);
        return r;
    }

    realscript::bytecode::Register LoadParam(
        std::uint32_t paramIdx,
        realscript::semantic::PrimitiveType t,
        realscript::semantic::SymbolId tid = 0u) {
        const auto r = AllocReg(t, tid);
        realscript::bytecode::Instruction ins{};
        ins.opcode = realscript::bytecode::Opcode::LoadParameter;
        ins.result = r;
        ins.index = paramIdx;
        ins.integerImmediate = static_cast<std::int64_t>(paramIdx);
        blk.instructions.push_back(ins);
        return r;
    }

    realscript::bytecode::Register ConstInt(std::int64_t v) {
        const auto r = AllocReg(realscript::semantic::PrimitiveType::Int);
        realscript::bytecode::Instruction ins{};
        ins.opcode = realscript::bytecode::Opcode::ConstantInt;
        ins.result = r;
        ins.integerImmediate = v;
        blk.instructions.push_back(ins);
        return r;
    }

    realscript::bytecode::Register ConstLong(std::int64_t v) {
        const auto rInt = ConstInt(v);
        const auto rLong = AllocReg(realscript::semantic::PrimitiveType::Long);
        realscript::bytecode::Instruction ins{};
        ins.opcode = realscript::bytecode::Opcode::ConvertIntToLong;
        ins.result = rLong;
        ins.operands = {rInt};
        blk.instructions.push_back(ins);
        return rLong;
    }

    realscript::bytecode::Register ConstDouble(double v) {
        const auto r = AllocReg(realscript::semantic::PrimitiveType::Double);
        realscript::bytecode::Instruction ins{};
        ins.opcode = realscript::bytecode::Opcode::ConstantDouble;
        ins.result = r;
        ins.doubleImmediate = v;
        blk.instructions.push_back(ins);
        return r;
    }

    realscript::bytecode::Register ConstBool(bool v) {
        const auto r = AllocReg(realscript::semantic::PrimitiveType::Bool);
        realscript::bytecode::Instruction ins{};
        ins.opcode = realscript::bytecode::Opcode::ConstantBool;
        ins.result = r;
        ins.boolImmediate = v;
        blk.instructions.push_back(ins);
        return r;
    }

    realscript::bytecode::Register ConstString(const char* s) {
        const auto r = AllocReg(realscript::semantic::PrimitiveType::String);
        realscript::bytecode::Instruction ins{};
        ins.opcode = realscript::bytecode::Opcode::ConstantString;
        ins.result = r;
        ins.stringImmediate = s;
        blk.instructions.push_back(ins);
        return r;
    }

    realscript::bytecode::Register CallExtern(
        std::uint32_t fnRefIdx,
        realscript::semantic::PrimitiveType retType,
        std::initializer_list<realscript::bytecode::Register> args) {
        const auto r = (retType == realscript::semantic::PrimitiveType::Void)
            ? realscript::bytecode::InvalidRegister
            : AllocReg(retType);
        realscript::bytecode::Instruction ins{};
        ins.opcode = realscript::bytecode::Opcode::Call;
        ins.result = r;
        ins.index = fnRefIdx;
        ins.operands = args;
        blk.instructions.push_back(ins);
        return r;
    }

    realscript::bytecode::Register LoadField(
        realscript::bytecode::Register objReg,
        std::uint16_t typeIndex,
        std::uint32_t fieldIdx,
        realscript::semantic::PrimitiveType fieldType) {
        const auto r = AllocReg(fieldType);
        realscript::bytecode::Instruction ins{};
        ins.opcode = realscript::bytecode::Opcode::LoadField;
        ins.result = r;
        ins.typeIndex = typeIndex;
        ins.index = fieldIdx;
        ins.operands = {objReg};
        blk.instructions.push_back(ins);
        return r;
    }

    void StoreField(
        realscript::bytecode::Register objReg,
        std::uint16_t typeIndex,
        std::uint32_t fieldIdx,
        realscript::bytecode::Register valReg) {
        realscript::bytecode::Instruction ins{};
        ins.opcode = realscript::bytecode::Opcode::StoreField;
        ins.result = realscript::bytecode::InvalidRegister;
        ins.typeIndex = typeIndex;
        ins.index = fieldIdx;
        ins.operands = {objReg, valReg};
        blk.instructions.push_back(ins);
    }

    realscript::bytecode::Function FinishVoid() {
        blk.terminator.kind = realscript::bytecode::TerminatorKind::ReturnVoid;
        fn.blocks.push_back(std::move(blk));
        return std::move(fn);
    }
};

void TestRealScriptVmGameplayBindings() {
    using namespace aero_engine;
    using realscript::semantic::PrimitiveType;

    // 1. Register ALL Aero.Engine bindings in this /GR- TU!
    realscript::game::GameApi api = realscript::game::createIsolatedGameApi();
    aero_engine::RegisterEngineScriptBindings(api);
    CHECK(api.valid());
    CHECK(api.errors().empty());

    // 2. Construct verified RealScript bytecode module with 2 gameplay classes:
    //    - Game::HeroScript::OnUpdate(double dt) calling spawn, group, raycast, impulse, signal, audio, input, save/load, logs
    //    - Game::SignalReceiver::OnFired() incrementing SignalCount when triggered by EmitSignal!
    BytecodeBuilder b("Game");

    auto makeField = [](std::size_t idx, const char* name, PrimitiveType t) {
        realscript::semantic::FieldSymbol f{};
        f.index = idx;
        f.name = name;
        f.type = t;
        return f;
    };

    realscript::semantic::TypeSymbol heroType{};
    heroType.moduleName = "Game";
    heroType.name = "HeroScript";
    heroType.kind = realscript::semantic::TypeKind::Class;
    heroType.id = realscript::semantic::stableTypeId("Game::HeroScript");
    heroType.fields = {
        makeField(0, "SpawnedId", PrimitiveType::Long),
        makeField(1, "GroupCount", PrimitiveType::Int),
        makeField(2, "RayHit2D", PrimitiveType::Long),
        makeField(3, "RayHit3D", PrimitiveType::Long),
        makeField(4, "VoiceId", PrimitiveType::Long),
        makeField(5, "LoadedSlot", PrimitiveType::String),
        makeField(6, "FoundUnique", PrimitiveType::Long),
        makeField(7, "ParentId", PrimitiveType::Long),
        makeField(8, "MoveX", PrimitiveType::Double),
        makeField(9, "JumpJust", PrimitiveType::Bool),
        makeField(10, "RotY", PrimitiveType::Double),
    };
    b.mod.types.push_back(heroType);

    realscript::semantic::TypeSymbol recvType{};
    recvType.moduleName = "Game";
    recvType.name = "SignalReceiver";
    recvType.kind = realscript::semantic::TypeKind::Class;
    recvType.id = realscript::semantic::stableTypeId("Game::SignalReceiver");
    recvType.fields = {
        makeField(0, "SignalCount", PrimitiveType::Int),
    };
    b.mod.types.push_back(recvType);

    // Declare external native references matching GameApi's "__rs_native_<Name>" binding names
    const auto fnSpawn = b.AddExternRef("Aero.Engine::__rs_native_SpawnEntity", PrimitiveType::Long, {PrimitiveType::String});
    const auto fnSetParent = b.AddExternRef("Aero.Engine::__rs_native_SetParent", PrimitiveType::Bool, {PrimitiveType::Long, PrimitiveType::Long});
    const auto fnGetParent = b.AddExternRef("Aero.Engine::__rs_native_GetParent", PrimitiveType::Long, {PrimitiveType::Long});
    const auto fnAddGroup = b.AddExternRef("Aero.Engine::__rs_native_AddToGroup", PrimitiveType::Bool, {PrimitiveType::Long, PrimitiveType::String});
    const auto fnGetGroupCount = b.AddExternRef("Aero.Engine::__rs_native_GetGroupCount", PrimitiveType::Int, {PrimitiveType::String});
    const auto fnFindUnique = b.AddExternRef("Aero.Engine::__rs_native_FindEntityByUniqueName", PrimitiveType::Long, {PrimitiveType::String});
    const auto fnSetRot = b.AddExternRef("Aero.Engine::__rs_native_SetEntityRotation", PrimitiveType::Bool, {PrimitiveType::Long, PrimitiveType::Double, PrimitiveType::Double, PrimitiveType::Double});
    const auto fnGetRotY = b.AddExternRef("Aero.Engine::__rs_native_GetEntityRotationY", PrimitiveType::Double, {PrimitiveType::Long});
    const auto fnSetScale = b.AddExternRef("Aero.Engine::__rs_native_SetEntityScale", PrimitiveType::Bool, {PrimitiveType::Long, PrimitiveType::Double, PrimitiveType::Double, PrimitiveType::Double});
    const auto fnRay2D = b.AddExternRef("Aero.Engine::__rs_native_Raycast2DHitEntity", PrimitiveType::Long, {PrimitiveType::Double, PrimitiveType::Double, PrimitiveType::Double, PrimitiveType::Double, PrimitiveType::Double});
    const auto fnRay3D = b.AddExternRef("Aero.Engine::__rs_native_Raycast3DHitEntity", PrimitiveType::Long, {PrimitiveType::Double, PrimitiveType::Double, PrimitiveType::Double, PrimitiveType::Double, PrimitiveType::Double, PrimitiveType::Double, PrimitiveType::Double});
    const auto fnImp2D = b.AddExternRef("Aero.Engine::__rs_native_AddImpulse2D", PrimitiveType::Bool, {PrimitiveType::Long, PrimitiveType::Double, PrimitiveType::Double});
    const auto fnImp3D = b.AddExternRef("Aero.Engine::__rs_native_AddImpulse3D", PrimitiveType::Bool, {PrimitiveType::Long, PrimitiveType::Double, PrimitiveType::Double, PrimitiveType::Double});
    const auto fnConnSig = b.AddExternRef("Aero.Engine::__rs_native_ConnectSignal", PrimitiveType::Bool, {PrimitiveType::Long, PrimitiveType::String, PrimitiveType::String, PrimitiveType::Long, PrimitiveType::String, PrimitiveType::String});
    const auto fnEmitSig = b.AddExternRef("Aero.Engine::__rs_native_EmitSignal", PrimitiveType::Bool, {PrimitiveType::Long, PrimitiveType::String});
    const auto fnPlayAudio = b.AddExternRef("Aero.Engine::__rs_native_PlayAudio", PrimitiveType::Long, {PrimitiveType::String, PrimitiveType::Double, PrimitiveType::Bool});
    const auto fnSetBus = b.AddExternRef("Aero.Engine::__rs_native_SetBusVolume", PrimitiveType::Bool, {PrimitiveType::String, PrimitiveType::Double});
    const auto fnSaveSlot = b.AddExternRef("Aero.Engine::__rs_native_SaveSlot", PrimitiveType::Bool, {PrimitiveType::String, PrimitiveType::String});
    const auto fnLoadSlot = b.AddExternRef("Aero.Engine::__rs_native_LoadSlot", PrimitiveType::String, {PrimitiveType::String});
    const auto fnAxisX = b.AddExternRef("Aero.Engine::__rs_native_GetAxis2DX", PrimitiveType::Double, {PrimitiveType::String});
    const auto fnJumpJust = b.AddExternRef("Aero.Engine::__rs_native_IsActionJustPressed", PrimitiveType::Bool, {PrimitiveType::String});
    const auto fnLog = b.AddExternRef("Aero.Engine::__rs_native_Log", PrimitiveType::Int, {PrimitiveType::String});
    const auto fnLogWarn = b.AddExternRef("Aero.Engine::__rs_native_LogWarning", PrimitiveType::Int, {PrimitiveType::String});
    const auto fnLogErr = b.AddExternRef("Aero.Engine::__rs_native_LogError", PrimitiveType::Int, {PrimitiveType::String});

    // Emit Game::HeroScript.OnUpdate(double dt)
    {
        FnEmitter em(
            b.nextSymId++,
            "HeroScript.OnUpdate",
            PrimitiveType::Void,
            {PrimitiveType::Object, PrimitiveType::Double},
            {heroType.id, 0u});
        const auto rThis = em.LoadParam(0u, PrimitiveType::Object, heroType.id);
        const auto rHeroId = em.ConstLong(1);
        const auto rRecvId = em.ConstLong(2);
        const auto rTarget3dId = em.ConstLong(3);

        // SpawnEntity("Bullet") + SetParent + GetParent + AddToGroup + GetGroupCount
        const auto rSpawned = em.CallExtern(fnSpawn, PrimitiveType::Long, {em.ConstString("Bullet")});
        em.StoreField(rThis, 0u, 0u, rSpawned);
        (void)em.CallExtern(fnSetParent, PrimitiveType::Bool, {rSpawned, rHeroId});
        const auto rParent = em.CallExtern(fnGetParent, PrimitiveType::Long, {rSpawned});
        em.StoreField(rThis, 0u, 7u, rParent);
        (void)em.CallExtern(fnAddGroup, PrimitiveType::Bool, {rSpawned, em.ConstString("bullets")});
        const auto rGrpCnt = em.CallExtern(fnGetGroupCount, PrimitiveType::Int, {em.ConstString("bullets")});
        em.StoreField(rThis, 0u, 1u, rGrpCnt);

        // FindEntityByUniqueName("%Boss3D")
        const auto rUniq = em.CallExtern(fnFindUnique, PrimitiveType::Long, {em.ConstString("%Boss3D")});
        em.StoreField(rThis, 0u, 6u, rUniq);

        // Transform rotation & scale
        (void)em.CallExtern(fnSetRot, PrimitiveType::Bool, {rHeroId, em.ConstDouble(0.0), em.ConstDouble(45.0), em.ConstDouble(0.0)});
        const auto rRotY = em.CallExtern(fnGetRotY, PrimitiveType::Double, {rHeroId});
        em.StoreField(rThis, 0u, 10u, rRotY);
        (void)em.CallExtern(fnSetScale, PrimitiveType::Bool, {rHeroId, em.ConstDouble(2.0), em.ConstDouble(2.0), em.ConstDouble(2.0)});

        // Raycast2D & Raycast3D
        const auto rHit2 = em.CallExtern(fnRay2D, PrimitiveType::Long, {
            em.ConstDouble(0.0), em.ConstDouble(0.0), em.ConstDouble(1.0), em.ConstDouble(0.0), em.ConstDouble(20.0)});
        em.StoreField(rThis, 0u, 2u, rHit2);
        const auto rHit3 = em.CallExtern(fnRay3D, PrimitiveType::Long, {
            em.ConstDouble(0.0), em.ConstDouble(0.0), em.ConstDouble(0.0),
            em.ConstDouble(0.0), em.ConstDouble(0.0), em.ConstDouble(-1.0), em.ConstDouble(25.0)});
        em.StoreField(rThis, 0u, 3u, rHit3);

        // AddImpulse2D & AddImpulse3D
        (void)em.CallExtern(fnImp2D, PrimitiveType::Bool, {rRecvId, em.ConstDouble(0.0), em.ConstDouble(12.0)});
        (void)em.CallExtern(fnImp3D, PrimitiveType::Bool, {rTarget3dId, em.ConstDouble(6.0), em.ConstDouble(0.0), em.ConstDouble(0.0)});

        // ConnectSignal + EmitSignal -> invokes SignalReceiver::OnFired()
        (void)em.CallExtern(fnConnSig, PrimitiveType::Bool, {
            rHeroId, em.ConstString(""), em.ConstString("FireSig"),
            rRecvId, em.ConstString("Game::SignalReceiver"), em.ConstString("OnFired")});
        (void)em.CallExtern(fnEmitSig, PrimitiveType::Bool, {rHeroId, em.ConstString("FireSig")});

        // Audio playback & bus volume
        const auto rVoice = em.CallExtern(fnPlayAudio, PrimitiveType::Long, {
            em.ConstString("tone:660:0.4"), em.ConstDouble(0.8), em.ConstBool(true)});
        em.StoreField(rThis, 0u, 4u, rVoice);
        (void)em.CallExtern(fnSetBus, PrimitiveType::Bool, {em.ConstString("SFX"), em.ConstDouble(0.5)});

        // SaveSlot & LoadSlot
        (void)em.CallExtern(fnSaveSlot, PrimitiveType::Bool, {em.ConstString("checkpoint"), em.ConstString("stage_7")});
        const auto rLoaded = em.CallExtern(fnLoadSlot, PrimitiveType::String, {em.ConstString("checkpoint")});
        em.StoreField(rThis, 0u, 5u, rLoaded);

        // Input Axis2D + JustPressed
        const auto rAx = em.CallExtern(fnAxisX, PrimitiveType::Double, {em.ConstString("Move")});
        em.StoreField(rThis, 0u, 8u, rAx);
        const auto rJp = em.CallExtern(fnJumpJust, PrimitiveType::Bool, {em.ConstString("Jump")});
        em.StoreField(rThis, 0u, 9u, rJp);

        // Structured Logs (Info, Warning, Error)
        (void)em.CallExtern(fnLog, PrimitiveType::Int, {em.ConstString("hero_info")});
        (void)em.CallExtern(fnLogWarn, PrimitiveType::Int, {em.ConstString("hero_warn")});
        (void)em.CallExtern(fnLogErr, PrimitiveType::Int, {em.ConstString("hero_err")});

        b.mod.functions.push_back(em.FinishVoid());
    }

    // Emit Game::SignalReceiver.OnFired()
    {
        FnEmitter em(
            b.nextSymId++,
            "SignalReceiver.OnFired",
            PrimitiveType::Void,
            {PrimitiveType::Object},
            {recvType.id});
        const auto rThis = em.LoadParam(0u, PrimitiveType::Object, recvType.id);
        const auto rCur = em.LoadField(rThis, 1u, 0u, PrimitiveType::Int);
        const auto rOne = em.ConstInt(1);
        const auto rNext = em.AllocReg(PrimitiveType::Int);
        realscript::bytecode::Instruction addIns{};
        addIns.opcode = realscript::bytecode::Opcode::AddInt;
        addIns.result = rNext;
        addIns.operands = {rCur, rOne};
        em.blk.instructions.push_back(addIns);
        em.StoreField(rThis, 1u, 0u, rNext);
        b.mod.functions.push_back(em.FinishVoid());
    }

    realscript::runtime::RuntimeError linkErr{};
    auto linked = realscript::runtime::ProgramImage::link({b.mod}, linkErr, /*verifyModules=*/true);
    if (!linked.has_value()) {
        std::fprintf(stderr, "[DIAG] ProgramImage::link error: %s\n", linkErr.message.c_str());
    }
    CHECK(linked.has_value());
    if (!linked.has_value()) return;

    auto progImg = std::make_shared<const realscript::runtime::ProgramImage>(std::move(*linked));
    const auto gameProgram = realscript::game::GameProgram::fromProgramImage(
        progImg, api.bindings(), {}, api.heap(), api.nativeHandles());

    // 3. Build SceneDocument & initialize EngineWorld
    SceneDocument doc;
    doc.SetSceneName("RuntimeBindingsScene");

    std::uint64_t heroId = 0u;
    {
        auto& hero = doc.CreateEntity("Hero"); // id = 1
        hero.localTransform.position = {0.0f, 0.0f, 0.0f};
        hero.scripts.push_back(ScriptComponentData{"Game::HeroScript", true, {}});
        heroId = hero.id;
    }

    std::uint64_t target2dId = 0u;
    {
        auto& target2D = doc.CreateEntity("Target2D"); // id = 2
        target2D.localTransform.position = {8.0f, 0.0f, 0.0f};
        target2D.scripts.push_back(ScriptComponentData{"Game::SignalReceiver", true, {}});
        target2dId = target2D.id;
    }

    std::uint64_t target3dId = 0u;
    {
        auto& target3D = doc.CreateEntity("Target3D"); // id = 3
        target3D.uniqueName = "Boss3D";
        target3D.localTransform.position = {0.0f, 0.0f, -10.0f};
        target3dId = target3D.id;
    }

    EngineWorld world;
    std::string initErr;
    CHECK(world.InitializeFromProgram(gameProgram, doc, realscript::game::SceneExecutionMode::Play, nullptr, &initErr));
    CHECK(initErr.empty());

    // Register physics bodies & audio source via the integrator-ready registration hooks
    RigidBodySpec2D rb2{};
    rb2.bodyType = RigidBodyType::Dynamic;
    rb2.mass = 2.0;
    rb2.gravityScale = 0.0;
    rb2.linearDamping = 0.0;
    rb2.halfExtents = {1.0, 1.0};
    CHECK(world.RegisterRigidBody2D(target2dId, rb2));

    RigidBodySpec3D rb3{};
    rb3.bodyType = RigidBodyType::Dynamic;
    rb3.mass = 3.0;
    rb3.gravityScale = 0.0;
    rb3.linearDamping = 0.0;
    rb3.halfExtents = {1.0, 1.0, 1.0};
    CHECK(world.RegisterRigidBody3D(target3dId, rb3));

    AudioSourceBinding srcBinding{};
    srcBinding.clipPath = "tone:520:0.5";
    srcBinding.volume = 0.5f;
    srcBinding.loop = true;
    srcBinding.spatial3D = true;
    srcBinding.playOnStart = true;
    CHECK(world.RegisterAudioSource(target3dId, srcBinding));

    // Feed input keys before StepPlayFrame
    world.FeedKeyState(InputKey::Space, true);
    world.FeedKeyState('D', true);

    // Execute Frame 1 -> runs HeroScript.OnUpdate inside the real RealScript VM!
    world.StepPlayFrame(1.0 / 60.0);

    ScenePropertyValue vJumpFrame1{};
    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "JumpJust", vJumpFrame1));
    if (const auto* bVal = std::get_if<bool>(&vJumpFrame1.data)) {
        CHECK(*bVal == true);
    } else {
        CHECK(false);
    }

    // Execute Frame 2 -> integrates impulses added during Frame 1's OnUpdate!
    world.StepPlayFrame(1.0 / 60.0);

    // 4. Verify EVERY script binding result!
    ScenePropertyValue vSpawned{}, vGroup{}, vRay2{}, vRay3{}, vVoice{}, vSlot{}, vUniq{}, vParent{}, vMoveX{}, vJump{}, vRotY{}, vSigCnt{};
    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "SpawnedId", vSpawned));
    const auto* spawnedPtr = std::get_if<std::int64_t>(&vSpawned.data);
    CHECK(spawnedPtr != nullptr && *spawnedPtr > 0);

    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "GroupCount", vGroup));
    const auto* groupPtr = std::get_if<std::int64_t>(&vGroup.data);
    CHECK(groupPtr != nullptr && *groupPtr >= 1);

    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "RayHit2D", vRay2));
    const auto* ray2Ptr = std::get_if<std::int64_t>(&vRay2.data);
    CHECK(ray2Ptr != nullptr && *ray2Ptr == static_cast<std::int64_t>(target2dId));

    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "RayHit3D", vRay3));
    const auto* ray3Ptr = std::get_if<std::int64_t>(&vRay3.data);
    CHECK(ray3Ptr != nullptr && *ray3Ptr == static_cast<std::int64_t>(target3dId));

    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "FoundUnique", vUniq));
    const auto* uniqPtr = std::get_if<std::int64_t>(&vUniq.data);
    CHECK(uniqPtr != nullptr && *uniqPtr == static_cast<std::int64_t>(target3dId));

    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "ParentId", vParent));
    const auto* parentPtr = std::get_if<std::int64_t>(&vParent.data);
    CHECK(parentPtr != nullptr && *parentPtr == static_cast<std::int64_t>(heroId));

    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "RotY", vRotY));
    const auto* rotYPtr = std::get_if<double>(&vRotY.data);
    CHECK(rotYPtr != nullptr && std::fabs(*rotYPtr - 45.0) < 1.5);

    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "VoiceId", vVoice));
    const auto* voicePtr = std::get_if<std::int64_t>(&vVoice.data);
    CHECK(voicePtr != nullptr && *voicePtr > 0);
    if (voicePtr) {
        const auto voiceId = static_cast<AudioVoiceId>(*voicePtr);
        CHECK(world.Audio().IsVoicePlaying(voiceId));
        CHECK(world.Audio().Stop(voiceId));
    }
    CHECK(std::fabs(world.Audio().GetBusVolume(AudioBus::SFX) - 0.5f) < 1e-4f);

    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "LoadedSlot", vSlot));
    const auto* slotPtr = std::get_if<std::string>(&vSlot.data);
    CHECK(slotPtr != nullptr && *slotPtr == "stage_7");
    CHECK(world.LoadSlot("checkpoint") == "stage_7");

    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "MoveX", vMoveX));
    const auto* moveXPtr = std::get_if<double>(&vMoveX.data);
    CHECK(moveXPtr != nullptr && std::fabs(*moveXPtr - 1.0) < 1e-4);

    // Frame 2 had Jump still held, so Frame 2 saw JumpJust == false!
    CHECK(world.ReadLiveScriptProperty(heroId, "Game::HeroScript", "JumpJust", vJump));
    const auto* jumpPtr = std::get_if<bool>(&vJump.data);
    CHECK(jumpPtr != nullptr && *jumpPtr == false);

    // SignalReceiver::OnFired was called via ConnectSignal + EmitSignal!
    CHECK(world.ReadLiveScriptProperty(target2dId, "Game::SignalReceiver", "SignalCount", vSigCnt));
    const auto* sigCntPtr = std::get_if<std::int64_t>(&vSigCnt.data);
    CHECK(sigCntPtr != nullptr && *sigCntPtr >= 1);

    // Impulses integrated cleanly onto 2D & 3D rigidbodies (impulse 12 / mass 2 = 6; impulse 6 / mass 3 = 2)
    CHECK(world.Physics().GetBody2DVelocity(target2dId).y >= 5.5);
    CHECK(world.Physics().GetBody3DVelocity(target3dId).x >= 1.5);

    // Structured logs & backwards-compatible ConsoleLogs
    CHECK(world.ConsoleLogs().size() >= 3u);
    CHECK(world.StructuredLogs().size() >= 3u);
    bool hasInfo = false, hasWarn = false, hasErr = false;
    for (const auto& entry : world.StructuredLogs()) {
        if (entry.level == EngineLogLevel::Info && entry.message == "hero_info") hasInfo = true;
        if (entry.level == EngineLogLevel::Warning && entry.message == "hero_warn") hasWarn = true;
        if (entry.level == EngineLogLevel::Error && entry.message == "hero_err") hasErr = true;
    }
    CHECK(hasInfo && hasWarn && hasErr);
    CHECK(world.ElapsedTime() > 0.03);

    // Physics state snapshot/restore through EngineWorld
    const auto physSnap = world.CapturePhysicsState();
    const auto physHash = world.PhysicsStateHash();
    world.StepPlayFrame(1.0 / 60.0);
    CHECK(world.PhysicsStateHash() != physHash);
    CHECK(world.RestorePhysicsState(physSnap));
    CHECK(world.PhysicsStateHash() == physHash);
}

void TestSceneDocumentAutoWiringInEngineWorld() {
    using namespace aero_engine;
    using realscript::semantic::PrimitiveType;

    // 1. Minimal verified RealScript bytecode module with Game::AutoSignalReceiver::OnPing()
    realscript::game::GameApi api = realscript::game::createIsolatedGameApi();
    aero_engine::RegisterEngineScriptBindings(api);
    CHECK(api.valid());

    BytecodeBuilder b("Game");
    realscript::semantic::FieldSymbol cntField{};
    cntField.index = 0u;
    cntField.name = "PingCount";
    cntField.type = PrimitiveType::Int;
    realscript::semantic::TypeSymbol recvType{};
    recvType.moduleName = "Game";
    recvType.name = "AutoSignalReceiver";
    recvType.kind = realscript::semantic::TypeKind::Class;
    recvType.id = realscript::semantic::stableTypeId("Game::AutoSignalReceiver");
    recvType.fields = {cntField};
    b.mod.types.push_back(recvType);

    {
        FnEmitter em(
            b.nextSymId++,
            "AutoSignalReceiver.OnPing",
            PrimitiveType::Void,
            {PrimitiveType::Object},
            {recvType.id});
        const auto rThis = em.LoadParam(0u, PrimitiveType::Object, recvType.id);
        const auto rCur = em.LoadField(rThis, 0u, 0u, PrimitiveType::Int);
        const auto rOne = em.ConstInt(1);
        const auto rNext = em.AllocReg(PrimitiveType::Int);
        realscript::bytecode::Instruction addIns{};
        addIns.opcode = realscript::bytecode::Opcode::AddInt;
        addIns.result = rNext;
        addIns.operands = {rCur, rOne};
        em.blk.instructions.push_back(addIns);
        em.StoreField(rThis, 0u, 0u, rNext);
        b.mod.functions.push_back(em.FinishVoid());
    }

    realscript::runtime::RuntimeError linkErr{};
    auto linked = realscript::runtime::ProgramImage::link({b.mod}, linkErr, /*verifyModules=*/true);
    CHECK(linked.has_value());
    if (!linked.has_value()) return;
    auto progImg = std::make_shared<const realscript::runtime::ProgramImage>(std::move(*linked));
    const auto gameProgram = realscript::game::GameProgram::fromProgramImage(
        progImg, api.bindings(), {}, api.heap(), api.nativeHandles());

    // 2. Author SceneDocument with rhi-renderer's extended components and round-trip via .ascene text
    SceneDocument doc;
    doc.SetSceneName("Wave1IntegratedWiringScene");

    std::uint64_t listenerId = 0u;
    {
        auto& listener = doc.CreateEntity("MainListener");
        listener.localTransform.position = {1.0f, 2.0f, 3.0f};
        AudioListenerData al{};
        al.primary = true;
        al.masterVolume = 0.65f;
        listener.audioListener = al;
        listenerId = listener.id;
    }

    std::uint64_t floorId = 0u;
    {
        auto& floor = doc.CreateEntity("Floor3D");
        floor.localTransform.position = {0.0f, 0.0f, 0.0f};
        Collider3DData c{};
        c.halfExtents = {10.0f, 0.5f, 10.0f};
        floor.collider3D = c;
        RigidBody3DData rb{};
        rb.bodyType = 0; // Static
        floor.rigidBody3D = rb;
        floorId = floor.id;
    }

    std::uint64_t crateId = 0u;
    {
        auto& crate = doc.CreateEntity("Crate3D");
        crate.localTransform.position = {0.0f, 5.0f, 0.0f};
        Collider3DData c{};
        c.halfExtents = {0.5f, 0.5f, 0.5f};
        crate.collider3D = c;
        RigidBody3DData rb{};
        rb.bodyType = 1; // Dynamic
        rb.mass = 2.0f;
        rb.gravityScale = 1.0f;
        rb.restitution = 0.3f;
        crate.rigidBody3D = rb;

        AudioSourceData as{};
        as.clipPath = "tone:440:0.6";
        as.volume = 0.75f;
        as.loop = true;
        as.playOnStart = true;
        as.spatial3D = true;
        as.maxDistance = 30.0f;
        crate.audioSource = as;
        crateId = crate.id;
    }

    std::uint64_t box2dId = 0u;
    {
        auto& box2d = doc.CreateEntity("Box2D");
        box2d.localTransform.position = {3.0f, 6.0f, 0.0f};
        Collider2DData c{};
        c.halfExtents = {0.5f, 0.5f};
        box2d.collider2D = c;
        RigidBody2DData rb{};
        rb.bodyType = 1; // Dynamic
        rb.mass = 1.5f;
        rb.gravityScale = 1.0f;
        box2d.rigidBody2D = rb;
        box2dId = box2d.id;
    }

    std::uint64_t receiverId = 0u;
    {
        auto& receiver = doc.CreateEntity("SignalTarget");
        receiver.scripts.push_back(ScriptComponentData{"Game::AutoSignalReceiver", true, {}});
        receiverId = receiver.id;
    }

    std::uint64_t emitterId = 0u;
    {
        auto& emitter = doc.CreateEntity("SignalEmitter");
        SignalConnectionData sc{};
        sc.sourceComponent = "";
        sc.signalName = "Ping";
        sc.targetEntityId = receiverId;
        sc.targetComponent = "Game::AutoSignalReceiver";
        sc.targetMethod = "OnPing";
        emitter.signals.push_back(sc);
        emitterId = emitter.id;
    }

    // Round-trip through .ascene serialization to verify full SceneDocument -> EngineWorld contract
    const std::string asceneText = doc.SerializeToText();
    SceneDocument parsedDoc;
    std::string parseErr;
    CHECK(parsedDoc.ParseFromText(asceneText, &parseErr));
    CHECK(parseErr.empty());

    EngineWorld world;
    std::string initErr;
    CHECK(world.InitializeFromProgram(gameProgram, parsedDoc, realscript::game::SceneExecutionMode::Play, nullptr, &initErr));
    CHECK(initErr.empty());

    // Verify AudioListenerData auto-wiring (position + master volume)
    CHECK(std::fabs(world.Audio().GetBusVolume(AudioBus::Master) - 0.65f) < 1e-4f);
    CHECK(std::fabs(world.Audio().Listener().position.x - 1.0f) < 1e-2f);
    CHECK(std::fabs(world.Audio().Listener().position.y - 2.0f) < 1e-2f);
    CHECK(std::fabs(world.Audio().Listener().position.z - 3.0f) < 1e-2f);

    // Verify AudioSourceData auto-wiring (playOnStart spawned active voice)
    CHECK(world.Audio().ActiveVoiceCount() >= 1u);

    // Verify RigidBody3DData & RigidBody2DData auto-wiring
    const auto* floorBody = world.Physics().FindBody3D(floorId);
    const auto* crateBody = world.Physics().FindBody3D(crateId);
    const auto* box2dBody = world.Physics().FindBody2D(box2dId);
    CHECK(floorBody != nullptr && floorBody->bodyType == RigidBodyType::Static);
    CHECK(crateBody != nullptr && crateBody->bodyType == RigidBodyType::Dynamic && std::fabs(crateBody->mass - 2.0) < 1e-4);
    CHECK(box2dBody != nullptr && box2dBody->bodyType == RigidBodyType::Dynamic && std::fabs(box2dBody->mass - 1.5) < 1e-4);

    // Move listener entity and step 30 play frames -> verify physics gravity & dynamic listener sync
    CHECK(world.SetLiveTransformProperty(listenerId, "Position.X", ScenePropertyValue(4.0)));
    for (int f = 0; f < 30; ++f) {
        world.StepPlayFrame(1.0 / 60.0);
    }
    CHECK(std::fabs(world.Audio().Listener().position.x - 4.0f) < 0.05f);
    const auto* crateAfter = world.Physics().FindBody3D(crateId);
    const auto* box2dAfter = world.Physics().FindBody2D(box2dId);
    CHECK(crateAfter != nullptr && crateAfter->position.y < 4.5);
    CHECK(box2dAfter != nullptr && box2dAfter->position.y < 5.5);

    // Verify SignalConnectionData auto-wiring -> invoking Game::AutoSignalReceiver::OnPing
    CHECK(world.EmitSceneSignal(emitterId, "Ping") == 1u);
    ScenePropertyValue pingVal{};
    CHECK(world.ReadLiveScriptProperty(receiverId, "Game::AutoSignalReceiver", "PingCount", pingVal));
    const auto* pingPtr = std::get_if<std::int64_t>(&pingVal.data);
    CHECK(pingPtr != nullptr && *pingPtr == 1);
}

} // namespace

int main() {
    TestDeterministicPhysics2DAnd3D();
    TestRaycastsAndOverlaps();
    TestWavLoaderSpatial3DAndAudioBuses();
    TestInputMapActionsAxesAndEdges();
    TestRealScriptVmGameplayBindings();
    TestSceneDocumentAutoWiringInEngineWorld();

    if (gFailures != 0) {
        std::fprintf(stderr, "engine_runtime_physics_audio_tests FAILED (%d failures)\n", gFailures);
        return 1;
    }
    std::printf("engine_runtime_physics_audio_tests PASSED (Zero-RTTI /GR-)\n");
    return 0;
}
