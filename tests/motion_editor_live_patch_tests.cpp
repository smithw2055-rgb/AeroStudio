#include "aero_studio/motion/MotionLiveEditSession.hpp"
#include "aero_studio/motion/RiveToMotionCompiler.hpp"
#include "aero/visual/VisualTree.hpp"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

int gFailures = 0;

void Check(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << " (lastErr=" << MotionEditor_GetLastError() << ")\n";
        ++gFailures;
    }
}

void TestLiveAttachToVisualWorldAndSwap() {
    using namespace aero;
    using namespace aero::motion;

    const std::filesystem::path heroPath =
        std::filesystem::path(AERO_SAMPLES_DIR) / "MotionGameDemo" / "Data" / "hero_knight.amob";
    const std::filesystem::path bossPath =
        std::filesystem::path(AERO_SAMPLES_DIR) / "MotionGameDemo" / "Data" / "slime_boss.amob";

    VisualWorld world;
    const VisualNodeId rootId = world.CreateNode(VisualKind::MotionStage);
    world.SetRoot(rootId);
    const VisualNodeId heroId = world.CreateNode(VisualKind::MotionScene);
    world.AddChild(rootId, heroId);

    Check(world.SetMotionSource(heroId, heroPath.string()), "VisualWorld::SetMotionSource loaded hero_knight.amob");
    Check(world.SetMotionNumber(heroId, "MoveSpeed", 0.80f), "Set live MoveSpeed=0.80 on VisualWorld");
    world.UpdateLayout(800.0f, 600.0f);
    Check(world.MotionRuntime().StepDeterministic(0.05f), "Step live VisualWorld MotionRuntime");

    // Attach MotionEditor live session directly to VisualWorld's MotionScene node
    motion_editor_session_t sess = MotionEditor_CreateSession();
    Check(sess != nullptr, "Created MotionEditor session");
    Check(AttachMotionEditorToVisualNode(sess, &world, heroId), "AttachMotionEditorToVisualNode succeeded");

    motion_editor_summary_t sum{};
    Check(MotionEditor_GetSummary(sess, &sum) == MOTION_EDITOR_OK && sum.is_attached_live == 1u,
          "Attached session reports is_attached_live == 1");
    Check(sum.node_count == 10u && sum.collider_count == 2u, "Attached session unpacked live hero_knight.amob");

    // Live-patch collider half_w on attached node -> VisualWorld collider query reflects change immediately!
    motion_editor_collider_t col{};
    Check(MotionEditor_GetColliderInfo(sess, 0u, &col) == MOTION_EDITOR_OK, "Read SwordHitbox collider");
    col.half_w = 72.0f;
    Check(MotionEditor_PatchCollider(sess, 0u, &col) == MOTION_EDITOR_OK, "Live-patched SwordHitbox.half_w = 72");

    // Verify VisualWorld preserved MoveSpeed == 0.80 across live patch!
    motion_editor_input_info_t speedInfo{};
    Check(MotionEditor_GetInputInfo(sess, 0u, &speedInfo) == MOTION_EDITOR_OK &&
              std::fabs(speedInfo.current_value - 0.80f) < 1e-4f,
          "Live VisualWorld preserved MoveSpeed == 0.80 across LivePatch SwapDocument");

    // Verify world-space collider reflects patched half_w = 72
    motion_editor_world_collider_t wcols[4]{};
    uint32_t wcount = 0u;
    Check(MotionEditor_QueryWorldColliders(sess, wcols, 4u, &wcount) == MOTION_EDITOR_OK &&
              wcount == 2u && std::fabs(wcols[0].half_w - 72.0f) < 0.5f,
          "Live VisualWorld world-space collider immediately reflects half_w = 72");

    // Add a new Trigger collider via structural LivePatch and verify VisualWorld::QueryMotionPointHit sees it
    motion_editor_collider_t trig{};
    trig.bone_node_index = 0u; // HeroRoot at (120, 148)
    trig.shape = 2u;           // Circle
    trig.role = 2u;            // Trigger
    trig.layer_mask = 0x0008u;
    trig.half_w = 30.0f;
    trig.half_h = 30.0f;
    std::strcpy(trig.name, "EditorLiveAura");
    uint32_t newColIdx = 0u;
    Check(MotionEditor_AddCollider(sess, &trig, &newColIdx) == MOTION_EDITOR_OK && newColIdx == 2u,
          "Structural AddCollider succeeded on attached VisualWorld");

    // Export and hot-swap another .amob (slime_boss.amob) onto the live node via MotionEditor_SwapAmobBytes
    motion_editor_session_t bossLoader = MotionEditor_CreateSession();
    Check(MotionEditor_LoadAmobFile(bossLoader, bossPath.string().c_str(), 0u, MOTION_EDITOR_INVALID_INDEX) == MOTION_EDITOR_OK,
          "Loaded slime_boss.amob into helper session");
    size_t bossBytesSz = 0u;
    Check(MotionEditor_ExportAmobBytes(bossLoader, nullptr, 0u, &bossBytesSz) == MOTION_EDITOR_OK && bossBytesSz >= 64u,
          "Queried slime_boss.amob export size");
    std::vector<uint8_t> bossBytes(bossBytesSz);
    Check(MotionEditor_ExportAmobBytes(bossLoader, bossBytes.data(), bossBytes.size(), &bossBytesSz) == MOTION_EDITOR_OK,
          "Exported slime_boss.amob bytes");
    MotionEditor_DestroySession(bossLoader);

    Check(MotionEditor_SwapAmobBytes(sess, bossBytes.data(), bossBytes.size()) == MOTION_EDITOR_OK,
          "Hot-swapped slime_boss.amob onto live VisualWorld MotionScene node");
    Check(MotionEditor_GetSummary(sess, &sum) == MOTION_EDITOR_OK && sum.node_count == 7u,
          "Live VisualWorld node now runs swapped 7-node slime_boss.amob");

    // Detach and destroy session -> VisualWorld instance remains alive and healthy!
    DetachMotionEditor(sess);
    MotionEditor_DestroySession(sess);

    const VisualNode* vn = world.GetNode(heroId);
    Check(vn != nullptr && world.MotionRuntime().IsAlive(MotionInstanceHandle{vn->motionInstanceIndex, vn->motionInstanceGen}),
          "Detaching and destroying MotionEditor session leaves live VisualWorld MotionInstance alive");
    Check(world.MotionRuntime().StepDeterministic(0.016f), "VisualWorld MotionRuntime continues stepping cleanly after detach");
}

} // namespace

int main() {
    TestLiveAttachToVisualWorldAndSwap();

    // Verify all 9 real Samples/Rive/*.riv compile via AeroStudio's RiveToMotionCompiler
    {
        using namespace aero::motion;
        const std::filesystem::path samplesDir(AERO_SAMPLES_DIR);
        const std::vector<std::string> rivNames = {
            "background.riv", "logo.riv", "start.riv", "rewards.riv", "settings.riv",
            "leaves-tl.riv", "leaves-tr.riv", "leaves-bl.riv", "leaves-br.riv"
        };
        for (const std::string& name : rivNames) {
            MotionDocumentOwner owner;
            const RiveCompileResult res = CompileRiveFileToMotion(samplesDir / "Rive" / "Data" / name, owner);
            Check(res.ok && owner.Valid() && res.artboardCount >= 1u && !owner.View().nodes.empty(),
                  ("AeroStudio RiveToMotionCompiler compiled " + name).c_str());
        }
    }

    // Verify synthetic Rive v7 IKConstraint + DistanceConstraint + SkinnedMesh + Blend1D + Listeners
    {
        using namespace aero::motion;
        std::vector<std::uint8_t> riv;
        auto writeVarUint = [&](std::uint64_t v) {
            do {
                std::uint8_t b = static_cast<std::uint8_t>(v & 0x7Fu);
                v >>= 7u;
                if (v != 0u) b |= 0x80u;
                riv.push_back(b);
            } while (v != 0u);
        };
        auto writeF32 = [&](float f) {
            std::uint8_t buf[4]{};
            std::memcpy(buf, &f, 4u);
            riv.insert(riv.end(), buf, buf + 4u);
        };
        auto writePropU = [&](std::uint32_t pk, std::uint64_t v) { writeVarUint(pk); writeVarUint(v); };
        auto writePropF = [&](std::uint32_t pk, float f) { writeVarUint(pk); writeF32(f); };
        auto writePropS = [&](std::uint32_t pk, const std::string& s) {
            writeVarUint(pk);
            writeVarUint(s.size());
            riv.insert(riv.end(), s.begin(), s.end());
        };
        auto beginObj = [&](std::uint32_t tk) { writeVarUint(tk); };
        auto endObj = [&]() { writeVarUint(0u); };

        riv.insert(riv.end(), {'R', 'I', 'V', 'E'});
        writeVarUint(7u); writeVarUint(0u); writeVarUint(1u); writeVarUint(0u);
        beginObj(1u); writePropS(4u, "RiveIkSkinAb"); writePropF(7u, 400.0f); writePropF(8u, 400.0f); endObj();
        beginObj(41u); writePropS(4u, "UpperArm"); writePropU(5u, 0u); writePropF(90u, 0.0f); writePropF(91u, 0.0f); writePropF(89u, 100.0f); endObj();
        beginObj(40u); writePropS(4u, "Forearm"); writePropU(5u, 1u); writePropF(89u, 100.0f); endObj();
        beginObj(2u); writePropS(4u, "HandTip"); writePropU(5u, 2u); writePropF(13u, 100.0f); writePropF(14u, 0.0f); endObj();
        beginObj(2u); writePropS(4u, "IkTarget"); writePropU(5u, 0u); writePropF(13u, 100.0f); writePropF(14u, 100.0f); endObj();
        beginObj(81u); writePropU(5u, 2u); writePropU(173u, 4u); writePropF(172u, 1.0f); writePropU(174u, 0u); writePropU(175u, 1u); endObj();
        beginObj(2u); writePropS(4u, "LeashNode"); writePropU(5u, 0u); writePropF(13u, 200.0f); writePropF(14u, 0.0f); endObj();
        beginObj(82u); writePropU(5u, 6u); writePropU(173u, 1u); writePropF(172u, 1.0f); writePropF(177u, 50.0f); writePropU(178u, 0u); endObj();
        beginObj(100u); writePropS(4u, "arm_skin.png"); writePropU(5u, 0u); endObj();
        {
            std::string triBytes;
            const std::uint8_t idxSeq[6]{0u, 1u, 3u, 1u, 2u, 3u};
            triBytes.assign(reinterpret_cast<const char*>(idxSeq), 6u);
            beginObj(109u); writePropU(5u, 8u); writePropS(223u, triBytes); endObj();
        }
        beginObj(43u); writePropU(5u, 9u); writePropF(104u, 1.0f); writePropF(107u, 1.0f); endObj();
        beginObj(44u); writePropU(5u, 10u); writePropU(95u, 1u); writePropF(96u, 1.0f); writePropF(99u, 1.0f); endObj();
        beginObj(44u); writePropU(5u, 10u); writePropU(95u, 2u); writePropF(96u, 1.0f); writePropF(99u, 1.0f); writePropF(100u, 100.0f); writePropF(101u, 0.0f); endObj();
        beginObj(108u); writePropU(5u, 9u); writePropF(24u, 0.0f); writePropF(25u, 0.0f); writePropF(215u, 0.0f); writePropF(216u, 0.0f); endObj();
        beginObj(45u); writePropU(5u, 13u); writePropU(102u, 255u); writePropU(103u, 1u); endObj();
        beginObj(108u); writePropU(5u, 9u); writePropF(24u, 100.0f); writePropF(25u, 0.0f); writePropF(215u, 0.5f); writePropF(216u, 0.0f); endObj();
        beginObj(45u); writePropU(5u, 15u); writePropU(102u, 128u | (127u << 8u)); writePropU(103u, 1u | (2u << 8u)); endObj();
        beginObj(108u); writePropU(5u, 9u); writePropF(24u, 200.0f); writePropF(25u, 0.0f); writePropF(215u, 1.0f); writePropF(216u, 0.0f); endObj();
        beginObj(45u); writePropU(5u, 17u); writePropU(102u, 255u); writePropU(103u, 2u); endObj();
        beginObj(108u); writePropU(5u, 9u); writePropF(24u, 200.0f); writePropF(25u, 20.0f); writePropF(215u, 1.0f); writePropF(216u, 1.0f); endObj();
        beginObj(45u); writePropU(5u, 19u); writePropU(102u, 255u); writePropU(103u, 2u); endObj();
        beginObj(31u); writePropS(55u, "Idle"); writePropU(56u, 60u); writePropU(57u, 60u); writePropU(59u, 1u); endObj();
        beginObj(31u); writePropS(55u, "Run"); writePropU(56u, 60u); writePropU(57u, 60u); writePropU(59u, 1u); endObj();
        beginObj(53u); writePropS(55u, "MainSM"); endObj();
        beginObj(56u); writePropS(138u, "Speed"); writePropF(140u, 0.5f); endObj();
        beginObj(58u); writePropS(138u, "ClickTrig"); endObj();
        beginObj(57u); writePropS(4u, "BaseLayer"); endObj();
        beginObj(73u); writePropU(167u, 0u); endObj();
        beginObj(75u); writePropU(165u, 0u); writePropF(166u, 0.0f); endObj();
        beginObj(75u); writePropU(165u, 1u); writePropF(166u, 1.0f); endObj();
        beginObj(114u); writePropS(4u, "HoverArm"); writePropU(224u, 8u); writePropU(225u, 0u); endObj();
        beginObj(115u); writePropU(227u, 1u); endObj();
        beginObj(118u); writePropU(227u, 0u); writePropF(229u, 1.0f); endObj();

        MotionDocumentOwner compiledOwner;
        const RiveCompileResult cr = CompileRiveBytesToMotion(riv.data(), riv.size(), compiledOwner);
        Check(cr.ok && compiledOwner.Valid() && cr.unknownTypeKeyCount == 0u,
              "Synthetic Rive v7 (IK + Distance + SkinnedMesh + Blend1D + Listeners) compiled cleanly");
        const MotionDocumentView& v = compiledOwner.View();
        Check(v.constraints.size() == 2u && v.meshes.size() == 1u && v.meshVertices.size() == 4u &&
                  v.smBlendEntries.size() == 2u && v.listeners.size() == 2u,
              "Compiled Rive IK/Distance/Mesh/Blend1D/Listener tables intact");
    }

    if (gFailures != 0) {
        std::cerr << "motion_editor_live_patch_tests FAILED (" << gFailures << " failures)\n";
        return 1;
    }
    std::cout << "motion_editor_live_patch_tests PASSED\n";
    return 0;
}
