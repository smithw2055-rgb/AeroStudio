#pragma once

#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace aero_studio {

enum class VisualGraphDomain : std::uint8_t {
    StateMachine = 0, // domain="fsm"
    BehaviorTree = 1, // domain="bt"
    ShaderGraph  = 2, // domain="shader"
};

struct VisualGraphViewNode {
    std::string id;
    std::string title;
    std::string category;
    float x = 0.0f;
    float y = 0.0f;
    std::vector<std::string> inputs;
    std::vector<std::string> outputs;
    bool isInitial = false;
    bool isActiveRuntime = false;
};

struct VisualGraphViewLink {
    std::string fromNodeId;
    std::string fromPin;
    std::string toNodeId;
    std::string toPin;
    std::string label;
    bool isHotRuntime = false;
};

struct GraphNodeCatalogEntry {
    std::string kind;
    std::string displayName;
    std::string category;
    std::string description;
};

class VisualGraphEditorController {
public:
    explicit VisualGraphEditorController(EditorTransactionBus& transactionBus);

    // Document creation, load & save (auto-detects domain="fsm" / "bt" / "shader")
    void NewGraph(VisualGraphDomain domain, std::string name = {});
    bool LoadFromText(std::string_view text, std::string* outError = nullptr);
    bool LoadFromFile(const std::filesystem::path& path, std::string* outError = nullptr);
    [[nodiscard]] std::string SerializeToText() const;
    bool SaveToFile(const std::filesystem::path& path = {}, std::string* outError = nullptr) const;

    [[nodiscard]] VisualGraphDomain Domain() const noexcept { return domain_; }
    [[nodiscard]] const std::filesystem::path& ActiveFilePath() const noexcept { return activeFilePath_; }
    [[nodiscard]] const StateGraphDocument& StateGraph() const noexcept { return stateDoc_; }
    [[nodiscard]] const BehaviorTreeDocument& BehaviorTree() const noexcept { return btDoc_; }
    [[nodiscard]] const ShaderGraphDocument& ShaderGraph() const noexcept { return shaderDoc_; }

    // Unified view projection for UI rendering
    [[nodiscard]] static std::vector<GraphNodeCatalogEntry> NodeCatalog(VisualGraphDomain domain);
    [[nodiscard]] std::vector<VisualGraphViewNode> BuildViewNodes() const;
    [[nodiscard]] std::vector<VisualGraphViewLink> BuildViewLinks() const;
    [[nodiscard]] std::optional<VisualGraphViewNode> FindViewNodeById(std::string_view nodeId) const;
    [[nodiscard]] bool HasNode(std::string_view nodeId) const noexcept;
    [[nodiscard]] bool CanConnectPins(
        std::string_view fromNode,
        std::string_view fromPin,
        std::string_view toNode,
        std::string_view toPin,
        std::string* outReason = nullptr) const;

    // Undoable mutations via EditorTransactionBus
    std::string AddNode(
        std::string_view kindOrTitle,
        float x,
        float y,
        std::string explicitId = {});
    bool RemoveNode(std::string_view nodeId);
    bool RemoveNodes(const std::vector<std::string>& nodeIds);
    bool MoveNode(std::string_view nodeId, float x, float y); // Coalesced in EditorTransactionBus
    bool MoveNodes(
        const std::vector<std::pair<std::string, std::pair<float, float>>>& nodePositions,
        std::string mergeKey = "VisualGraph.MoveNodes");
    bool ConnectPins(
        std::string_view fromNode,
        std::string_view fromPin,
        std::string_view toNode,
        std::string_view toPin,
        std::string_view label = {});
    bool DisconnectLink(
        std::string_view fromNode,
        std::string_view toNode,
        std::string_view toPinOrLabel = {});
    bool SetNodeProperty(
        std::string_view nodeId,
        std::string_view key,
        std::string_view value,
        std::string mergeKey = {});

    // Deterministic compilation: FSM/BT -> .g.rs, ShaderGraph -> GLSL 330 fragment shader
    bool CompileOutput(
        std::string& outGeneratedCode,
        bool& outIsGlsl,
        std::string* outError = nullptr) const;

    // Runtime Debug Highlighting (fed by IRuntimeSessionBridge / DAP state)
    bool SetActiveRuntimeStateOrNode(std::string_view activeStateOrNodeId);
    void ClearLivePieHighlight() noexcept;
    [[nodiscard]] const std::unordered_set<std::string>& ActiveRuntimeNodeIds() const noexcept {
        return activeRuntimeNodeIds_;
    }

    // Engine-free analytical sphere preview generator for ShaderGraph ("viewport://shader_preview")
    bool RenderShaderPreviewRgba(
        std::uint32_t width,
        std::uint32_t height,
        std::vector<std::uint8_t>& outRgba,
        float elapsedTimeSeconds = 0.0f,
        float yawDegrees = 25.0f,
        std::string* outError = nullptr) const;

private:
    struct GraphStateSnapshot {
        VisualGraphDomain domain = VisualGraphDomain::StateMachine;
        StateGraphDocument stateDoc{};
        BehaviorTreeDocument btDoc{};
        ShaderGraphDocument shaderDoc{};
        std::unordered_map<std::string, std::pair<float, float>> nodePositions;
    };

    [[nodiscard]] GraphStateSnapshot CaptureSnapshot() const;
    void RestoreSnapshot(const GraphStateSnapshot& snap);
    bool CommitStateChange(
        std::string description,
        const GraphStateSnapshot& beforeSnap,
        const GraphStateSnapshot& afterSnap,
        std::string mergeKey = {});

    [[nodiscard]] std::string GenerateUniqueNodeId(std::string_view baseHint) const;
    [[nodiscard]] std::pair<float, float> GetNodePosition(std::string_view nodeId, std::size_t fallbackIndex) const noexcept;
    void SyncPositionsFromDocs();
    void ParsePositionComments(std::string_view text);
    void ExtractPreviewPbrColors(float (&outBaseRgb)[3], float& outRoughness) const noexcept;

    EditorTransactionBus& transactionBus_;
    VisualGraphDomain domain_ = VisualGraphDomain::StateMachine;
    std::filesystem::path activeFilePath_;
    StateGraphDocument stateDoc_{};
    BehaviorTreeDocument btDoc_{};
    ShaderGraphDocument shaderDoc_{};
    std::unordered_map<std::string, std::pair<float, float>> nodePositions_;

    std::unordered_set<std::string> activeRuntimeNodeIds_;
    std::unordered_set<std::string> hotRuntimeLinkKeys_;
    std::string lastPrimaryRuntimeNodeId_;
};

} // namespace aero_studio
