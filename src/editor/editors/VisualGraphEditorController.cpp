#include "aero_studio/editors/VisualGraphEditorController.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>

namespace aero_studio {

namespace {

[[nodiscard]] std::string ToLowerCopy(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (const char ch : sv) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

[[nodiscard]] std::string_view TrimSv(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1u);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1u);
    }
    return s;
}

[[nodiscard]] std::string ExtractQuotedAttr(std::string_view line, std::string_view key) {
    const std::string pat = std::string(key) + "=\"";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return {};
    const std::size_t s = p + pat.size();
    const std::size_t e = line.find('"', s);
    return e == std::string_view::npos ? std::string{} : std::string(line.substr(s, e - s));
}

[[nodiscard]] std::string SanitizeIdentifier(std::string_view raw, std::string_view fallback) {
    std::string out;
    out.reserve(raw.size());
    for (const char ch : raw) {
        const unsigned char uch = static_cast<unsigned char>(ch);
        if (std::isalnum(uch) || ch == '_') {
            out.push_back(ch);
        } else if (ch == ' ' || ch == '-' || ch == ':' || ch == '.') {
            if (!out.empty() && out.back() != '_') {
                out.push_back('_');
            }
        }
    }
    while (!out.empty() && out.back() == '_') {
        out.pop_back();
    }
    if (out.empty()) {
        out = std::string(fallback);
    }
    if (!out.empty() && std::isdigit(static_cast<unsigned char>(out.front()))) {
        out.insert(out.begin(), 'n');
    }
    return out;
}

[[nodiscard]] bool ParseBoolValue(std::string_view sv) noexcept {
    const std::string low = ToLowerCopy(TrimSv(sv));
    return low == "true" || low == "1" || low == "yes" || low == "on";
}

[[nodiscard]] bool ParseFloatValue(std::string_view sv, float& outVal) noexcept {
    const std::string trimmed(TrimSv(sv));
    if (trimmed.empty()) return false;
    char* endPtr = nullptr;
    const float v = std::strtof(trimmed.c_str(), &endPtr);
    if (endPtr == trimmed.c_str()) return false;
    outVal = v;
    return true;
}

[[nodiscard]] bool ParseColorValue(std::string_view sv, float (&outRgba)[4]) noexcept {
    const std::string trimmed(TrimSv(sv));
    if (trimmed.empty()) return false;

    if (trimmed.front() == '#' && (trimmed.size() == 7u || trimmed.size() == 9u)) {
        auto parseHexByte = [](const char* p, float& outF) -> bool {
            char buf[3] = {p[0], p[1], '\0'};
            char* endPtr = nullptr;
            const unsigned long v = std::strtoul(buf, &endPtr, 16);
            if (endPtr != buf + 2) return false;
            outF = static_cast<float>(v) / 255.0f;
            return true;
        };
        float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
        if (!parseHexByte(trimmed.c_str() + 1, r) ||
            !parseHexByte(trimmed.c_str() + 3, g) ||
            !parseHexByte(trimmed.c_str() + 5, b)) {
            return false;
        }
        if (trimmed.size() == 9u && !parseHexByte(trimmed.c_str() + 7, a)) {
            return false;
        }
        outRgba[0] = r;
        outRgba[1] = g;
        outRgba[2] = b;
        outRgba[3] = a;
        return true;
    }

    float parsed[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    int count = 0;
    std::size_t pos = 0u;
    while (pos <= trimmed.size() && count < 4) {
        const std::size_t comma = trimmed.find(',', pos);
        const std::string_view part = (comma == std::string::npos)
            ? std::string_view(trimmed).substr(pos)
            : std::string_view(trimmed).substr(pos, comma - pos);
        float f = 0.0f;
        if (!ParseFloatValue(part, f)) return false;
        parsed[count++] = f;
        if (comma == std::string::npos) break;
        pos = comma + 1u;
    }
    if (count < 3) return false;
    outRgba[0] = parsed[0];
    outRgba[1] = parsed[1];
    outRgba[2] = parsed[2];
    outRgba[3] = (count == 4) ? parsed[3] : 1.0f;
    return true;
}

[[nodiscard]] const char* BtKindName(BtNodeKind kind) noexcept {
    switch (kind) {
    case BtNodeKind::Selector: return "Selector";
    case BtNodeKind::Sequence: return "Sequence";
    case BtNodeKind::Condition: return "Condition";
    case BtNodeKind::Action: return "Action";
    }
    return "Action";
}

[[nodiscard]] bool TryParseBtKind(std::string_view raw, BtNodeKind& outKind) noexcept {
    const std::string low = ToLowerCopy(TrimSv(raw));
    if (low == "selector") { outKind = BtNodeKind::Selector; return true; }
    if (low == "sequence") { outKind = BtNodeKind::Sequence; return true; }
    if (low == "condition") { outKind = BtNodeKind::Condition; return true; }
    if (low == "action") { outKind = BtNodeKind::Action; return true; }
    return false;
}

[[nodiscard]] const char* ShaderOpName(ShaderNodeOp op) noexcept {
    switch (op) {
    case ShaderNodeOp::UvCoord: return "UvCoord";
    case ShaderNodeOp::TimeScalar: return "TimeScalar";
    case ShaderNodeOp::ColorConst: return "ColorConst";
    case ShaderNodeOp::FloatConst: return "FloatConst";
    case ShaderNodeOp::Multiply: return "Multiply";
    case ShaderNodeOp::Add: return "Add";
    case ShaderNodeOp::Lerp: return "Lerp";
    case ShaderNodeOp::Fresnel: return "Fresnel";
    case ShaderNodeOp::PbrMaster: return "PbrMaster";
    }
    return "ColorConst";
}

[[nodiscard]] const char* ShaderOpCategory(ShaderNodeOp op) noexcept {
    switch (op) {
    case ShaderNodeOp::UvCoord:
    case ShaderNodeOp::TimeScalar:
    case ShaderNodeOp::Fresnel:
        return "Input";
    case ShaderNodeOp::ColorConst:
    case ShaderNodeOp::FloatConst:
        return "Constant";
    case ShaderNodeOp::Multiply:
    case ShaderNodeOp::Add:
    case ShaderNodeOp::Lerp:
        return "Math";
    case ShaderNodeOp::PbrMaster:
        return "Output";
    }
    return "Shader";
}

[[nodiscard]] bool TryParseShaderOp(std::string_view raw, ShaderNodeOp& outOp) noexcept {
    const std::string low = ToLowerCopy(TrimSv(raw));
    if (low == "uvcoord" || low == "uv") { outOp = ShaderNodeOp::UvCoord; return true; }
    if (low == "timescalar" || low == "time") { outOp = ShaderNodeOp::TimeScalar; return true; }
    if (low == "colorconst" || low == "color") { outOp = ShaderNodeOp::ColorConst; return true; }
    if (low == "floatconst" || low == "float" || low == "scalar") { outOp = ShaderNodeOp::FloatConst; return true; }
    if (low == "multiply" || low == "mul") { outOp = ShaderNodeOp::Multiply; return true; }
    if (low == "add") { outOp = ShaderNodeOp::Add; return true; }
    if (low == "lerp" || low == "mix") { outOp = ShaderNodeOp::Lerp; return true; }
    if (low == "fresnel") { outOp = ShaderNodeOp::Fresnel; return true; }
    if (low == "pbrmaster" || low == "master" || low == "pbr") { outOp = ShaderNodeOp::PbrMaster; return true; }
    return false;
}

[[nodiscard]] std::string MakeLinkKey(std::string_view fromId, std::string_view toId) {
    std::string k;
    k.reserve(fromId.size() + toId.size() + 2u);
    k.append(fromId);
    k.append("->");
    k.append(toId);
    return k;
}

[[nodiscard]] bool HasPathInBt(
    const BehaviorTreeDocument& doc,
    std::string_view startId,
    std::string_view targetId) {
    if (startId == targetId) return true;
    std::unordered_set<std::string> visited;
    std::vector<std::string> stack;
    stack.emplace_back(startId);
    while (!stack.empty()) {
        const std::string cur = std::move(stack.back());
        stack.pop_back();
        if (!visited.insert(cur).second) continue;
        for (const auto& n : doc.nodes) {
            if (n.id != cur) continue;
            for (const auto& child : n.childIds) {
                if (child == targetId) return true;
                stack.push_back(child);
            }
        }
    }
    return false;
}

[[nodiscard]] bool HasPathInShader(
    const ShaderGraphDocument& doc,
    std::string_view consumerId,
    std::string_view producerId) {
    // Returns true if producerId already depends (directly or transitively) on consumerId
    if (consumerId == producerId) return true;
    std::unordered_set<std::string> visited;
    std::vector<std::string> stack;
    stack.emplace_back(producerId);
    while (!stack.empty()) {
        const std::string cur = std::move(stack.back());
        stack.pop_back();
        if (!visited.insert(cur).second) continue;
        for (const auto& n : doc.nodes) {
            if (n.id != cur) continue;
            const std::string* inputs[3] = {&n.inputA, &n.inputB, &n.inputT};
            for (const std::string* inp : inputs) {
                if (inp->empty()) continue;
                if (*inp == consumerId) return true;
                stack.push_back(*inp);
            }
        }
    }
    return false;
}

template <typename SnapshotT>
class GraphSnapshotCommand final : public IEditorCommand {
public:
    GraphSnapshotCommand(
        std::string description,
        SnapshotT beforeSnap,
        SnapshotT afterSnap,
        std::function<void(const SnapshotT&)> applyFn,
        std::string mergeKey = {})
        : description_(std::move(description)),
          before_(std::move(beforeSnap)),
          after_(std::move(afterSnap)),
          applyFn_(std::move(applyFn)),
          mergeKey_(std::move(mergeKey)) {}

    bool Execute() override {
        if (!applyFn_) return false;
        applyFn_(after_);
        return true;
    }

    void Undo() override {
        if (applyFn_) {
            applyFn_(before_);
        }
    }

    [[nodiscard]] std::string Description() const override { return description_; }
    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }

    bool TryMergeWith(const IEditorCommand& newerCmd) override {
        if (mergeKey_.empty() || newerCmd.MergeKey() != mergeKey_) return false;
        const auto* other = dynamic_cast<const GraphSnapshotCommand<SnapshotT>*>(&newerCmd);
        if (!other) return false;
        after_ = other->after_;
        return true;
    }

private:
    std::string description_;
    SnapshotT before_;
    SnapshotT after_;
    std::function<void(const SnapshotT&)> applyFn_;
    std::string mergeKey_;
};

} // namespace

VisualGraphEditorController::VisualGraphEditorController(EditorTransactionBus& transactionBus)
    : transactionBus_(transactionBus) {
    NewGraph(VisualGraphDomain::StateMachine);
}

void VisualGraphEditorController::NewGraph(VisualGraphDomain domain, std::string name) {
    domain_ = domain;
    activeFilePath_.clear();
    stateDoc_ = StateGraphDocument{};
    btDoc_ = BehaviorTreeDocument{};
    shaderDoc_ = ShaderGraphDocument{};
    nodePositions_.clear();
    ClearLivePieHighlight();

    if (domain_ == VisualGraphDomain::StateMachine) {
        if (!name.empty()) stateDoc_.className = std::move(name);
        stateDoc_.states.push_back(StateNodeSpec{"Idle", "Idle", 80.0f, 100.0f, true, {}, {}});
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        if (!name.empty()) btDoc_.className = std::move(name);
        btDoc_.rootNodeId = "root";
        btDoc_.nodes.push_back(BehaviorTreeNodeSpec{"root", BtNodeKind::Selector, {}, {}, 120.0f, 60.0f});
    } else {
        if (!name.empty()) shaderDoc_.materialName = std::move(name);
        ShaderNodeSpec col{};
        col.id = "base_col";
        col.op = ShaderNodeOp::ColorConst;
        col.values[0] = 0.75f;
        col.values[1] = 0.80f;
        col.values[2] = 0.88f;
        col.values[3] = 1.0f;
        ShaderNodeSpec master{};
        master.id = "master";
        master.op = ShaderNodeOp::PbrMaster;
        master.inputA = "base_col";
        shaderDoc_.nodes.push_back(col);
        shaderDoc_.nodes.push_back(master);
        nodePositions_["base_col"] = {60.0f, 120.0f};
        nodePositions_["master"] = {320.0f, 120.0f};
    }
    SyncPositionsFromDocs();
}

bool VisualGraphEditorController::LoadFromText(std::string_view text, std::string* outError) {
    VisualGraphDomain detected = VisualGraphDomain::StateMachine;
    if (text.find("domain=\"bt\"") != std::string_view::npos ||
        text.find("bt_node ") != std::string_view::npos) {
        detected = VisualGraphDomain::BehaviorTree;
    } else if (text.find("domain=\"shader\"") != std::string_view::npos ||
               text.find("shader_node ") != std::string_view::npos) {
        detected = VisualGraphDomain::ShaderGraph;
    }

    StateGraphDocument nextState{};
    BehaviorTreeDocument nextBt{};
    ShaderGraphDocument nextShader{};

    bool ok = false;
    if (detected == VisualGraphDomain::StateMachine) {
        ok = nextState.ParseFromText(text, outError);
    } else if (detected == VisualGraphDomain::BehaviorTree) {
        ok = nextBt.ParseFromText(text, outError);
    } else {
        ok = nextShader.ParseFromText(text, outError);
    }
    if (!ok) {
        return false;
    }

    domain_ = detected;
    stateDoc_ = std::move(nextState);
    btDoc_ = std::move(nextBt);
    shaderDoc_ = std::move(nextShader);
    nodePositions_.clear();
    ClearLivePieHighlight();

    SyncPositionsFromDocs();
    ParsePositionComments(text);
    // Reflect parsed position comments back into BT node specs as well
    if (domain_ == VisualGraphDomain::BehaviorTree) {
        for (auto& n : btDoc_.nodes) {
            if (const auto it = nodePositions_.find(n.id); it != nodePositions_.end()) {
                n.x = it->second.first;
                n.y = it->second.second;
            }
        }
    }
    return true;
}

bool VisualGraphEditorController::LoadFromFile(const std::filesystem::path& path, std::string* outError) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        if (outError) *outError = "Failed to open graph file: " + path.string();
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    if (!LoadFromText(ss.str(), outError)) {
        return false;
    }
    activeFilePath_ = path;
    return true;
}

std::string VisualGraphEditorController::SerializeToText() const {
    std::string out;
    if (domain_ == VisualGraphDomain::StateMachine) {
        out = stateDoc_.SerializeToText();
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        out = btDoc_.SerializeToText();
        if (!btDoc_.nodes.empty()) {
            out.push_back('\n');
            for (std::size_t i = 0; i < btDoc_.nodes.size(); ++i) {
                const auto& n = btDoc_.nodes[i];
                const auto [px, py] = GetNodePosition(n.id, i);
                char buf[96];
                std::snprintf(buf, sizeof(buf), "%.1f,%.1f", px, py);
                out += "# @node-pos id=\"" + n.id + "\" pos=" + buf + "\n";
            }
        }
    } else {
        out = shaderDoc_.SerializeToText();
        if (!shaderDoc_.nodes.empty()) {
            out.push_back('\n');
            for (std::size_t i = 0; i < shaderDoc_.nodes.size(); ++i) {
                const auto& n = shaderDoc_.nodes[i];
                const auto [px, py] = GetNodePosition(n.id, i);
                char buf[96];
                std::snprintf(buf, sizeof(buf), "%.1f,%.1f", px, py);
                out += "# @node-pos id=\"" + n.id + "\" pos=" + buf + "\n";
            }
        }
    }
    return out;
}

bool VisualGraphEditorController::SaveToFile(const std::filesystem::path& path, std::string* outError) const {
    const std::filesystem::path target = path.empty() ? activeFilePath_ : path;
    if (target.empty()) {
        if (outError) *outError = "No target path specified for saving graph";
        return false;
    }
    std::error_code ec;
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
    }
    std::ofstream ofs(target, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        if (outError) *outError = "Failed to open graph file for writing: " + target.string();
        return false;
    }
    const std::string text = SerializeToText();
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!ofs.good()) {
        if (outError) *outError = "Failed while writing graph file: " + target.string();
        return false;
    }
    return true;
}

std::vector<VisualGraphViewNode> VisualGraphEditorController::BuildViewNodes() const {
    std::vector<VisualGraphViewNode> out;
    if (domain_ == VisualGraphDomain::StateMachine) {
        out.reserve(stateDoc_.states.size());
        for (const auto& s : stateDoc_.states) {
            VisualGraphViewNode vn{};
            vn.id = s.id;
            vn.title = s.title.empty() ? s.id : s.title;
            vn.category = "State";
            vn.x = s.x;
            vn.y = s.y;
            vn.inputs = {"In"};
            vn.outputs = {"Out"};
            vn.isInitial = s.isInitial;
            vn.isActiveRuntime = activeRuntimeNodeIds_.count(s.id) > 0u;
            out.push_back(std::move(vn));
        }
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        out.reserve(btDoc_.nodes.size());
        for (std::size_t i = 0; i < btDoc_.nodes.size(); ++i) {
            const auto& n = btDoc_.nodes[i];
            const auto [px, py] = GetNodePosition(n.id, i);
            VisualGraphViewNode vn{};
            vn.id = n.id;
            vn.category = BtKindName(n.kind);
            vn.title = n.hookName.empty() ? (vn.category + ": " + n.id) : n.hookName;
            vn.x = px;
            vn.y = py;
            vn.inputs = {"Parent"};
            if (n.kind == BtNodeKind::Selector || n.kind == BtNodeKind::Sequence) {
                vn.outputs = {"Children"};
            }
            vn.isInitial = (n.id == btDoc_.rootNodeId);
            vn.isActiveRuntime = activeRuntimeNodeIds_.count(n.id) > 0u;
            out.push_back(std::move(vn));
        }
    } else {
        out.reserve(shaderDoc_.nodes.size());
        for (std::size_t i = 0; i < shaderDoc_.nodes.size(); ++i) {
            const auto& n = shaderDoc_.nodes[i];
            const auto [px, py] = GetNodePosition(n.id, i);
            VisualGraphViewNode vn{};
            vn.id = n.id;
            vn.title = std::string(ShaderOpName(n.op)) + " (" + n.id + ")";
            vn.category = ShaderOpCategory(n.op);
            vn.x = px;
            vn.y = py;
            vn.isInitial = (n.op == ShaderNodeOp::PbrMaster);
            vn.isActiveRuntime = false;

            switch (n.op) {
            case ShaderNodeOp::UvCoord:
            case ShaderNodeOp::TimeScalar:
            case ShaderNodeOp::ColorConst:
            case ShaderNodeOp::FloatConst:
            case ShaderNodeOp::Fresnel:
                vn.outputs = {"Out"};
                break;
            case ShaderNodeOp::Multiply:
            case ShaderNodeOp::Add:
                vn.inputs = {"A", "B"};
                vn.outputs = {"Out"};
                break;
            case ShaderNodeOp::Lerp:
                vn.inputs = {"A", "B", "T"};
                vn.outputs = {"Out"};
                break;
            case ShaderNodeOp::PbrMaster:
                vn.inputs = {"Albedo", "Roughness", "Alpha"};
                break;
            }
            out.push_back(std::move(vn));
        }
    }
    return out;
}

std::vector<VisualGraphViewLink> VisualGraphEditorController::BuildViewLinks() const {
    std::vector<VisualGraphViewLink> out;
    if (domain_ == VisualGraphDomain::StateMachine) {
        out.reserve(stateDoc_.transitions.size());
        for (const auto& tr : stateDoc_.transitions) {
            VisualGraphViewLink vl{};
            vl.fromNodeId = tr.fromStateId;
            vl.fromPin = "Out";
            vl.toNodeId = tr.toStateId;
            vl.toPin = "In";
            vl.label = tr.triggerName;
            vl.isHotRuntime = hotRuntimeLinkKeys_.count(MakeLinkKey(tr.fromStateId, tr.toStateId)) > 0u;
            out.push_back(std::move(vl));
        }
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        for (const auto& n : btDoc_.nodes) {
            for (std::size_t idx = 0; idx < n.childIds.size(); ++idx) {
                VisualGraphViewLink vl{};
                vl.fromNodeId = n.id;
                vl.fromPin = "Children";
                vl.toNodeId = n.childIds[idx];
                vl.toPin = "Parent";
                vl.label = "#" + std::to_string(idx);
                vl.isHotRuntime = hotRuntimeLinkKeys_.count(MakeLinkKey(n.id, n.childIds[idx])) > 0u;
                out.push_back(std::move(vl));
            }
        }
    } else {
        for (const auto& n : shaderDoc_.nodes) {
            if (!n.inputA.empty()) {
                out.push_back(VisualGraphViewLink{
                    n.inputA,
                    "Out",
                    n.id,
                    n.op == ShaderNodeOp::PbrMaster ? "Albedo" : "A",
                    n.op == ShaderNodeOp::PbrMaster ? "Albedo" : "A",
                    false});
            }
            if (!n.inputB.empty()) {
                out.push_back(VisualGraphViewLink{
                    n.inputB,
                    "Out",
                    n.id,
                    n.op == ShaderNodeOp::PbrMaster ? "Roughness" : "B",
                    n.op == ShaderNodeOp::PbrMaster ? "Roughness" : "B",
                    false});
            }
            if (!n.inputT.empty()) {
                out.push_back(VisualGraphViewLink{
                    n.inputT,
                    "Out",
                    n.id,
                    n.op == ShaderNodeOp::PbrMaster ? "Alpha" : "T",
                    n.op == ShaderNodeOp::PbrMaster ? "Alpha" : "T",
                    false});
            }
        }
    }
    return out;
}

std::vector<GraphNodeCatalogEntry> VisualGraphEditorController::NodeCatalog(VisualGraphDomain domain) {
    if (domain == VisualGraphDomain::StateMachine) {
        return {
            {"State", "State", "StateMachine", "Finite state machine node with enter/tick hooks"},
        };
    }
    if (domain == VisualGraphDomain::BehaviorTree) {
        return {
            {"Selector", "Selector", "Composite", "Runs children until one succeeds"},
            {"Sequence", "Sequence", "Composite", "Runs children while all succeed"},
            {"Condition", "Condition", "Decorator", "Evaluates blackboard key & threshold"},
            {"Action", "Action", "Leaf", "Executes gameplay action hook"},
        };
    }
    return {
        {"ColorConst", "Color Constant", "Input", "RGBA constant color value"},
        {"FloatConst", "Float Constant", "Input", "Scalar float constant"},
        {"UvCoord", "UV Coordinates", "Input", "Surface texture coordinates"},
        {"TimeScalar", "Time", "Input", "Elapsed shader time scalar"},
        {"Fresnel", "Fresnel", "Math", "View-angle rim factor"},
        {"Add", "Add", "Math", "A + B component-wise sum"},
        {"Multiply", "Multiply", "Math", "A * B component-wise product"},
        {"Lerp", "Lerp", "Math", "Linearly interpolate A to B by T"},
        {"PbrMaster", "PBR Master", "Output", "Final Albedo & Roughness surface output"},
    };
}

std::optional<VisualGraphViewNode> VisualGraphEditorController::FindViewNodeById(std::string_view nodeId) const {
    const auto nodes = BuildViewNodes();
    for (const auto& n : nodes) {
        if (n.id == nodeId) return n;
    }
    return std::nullopt;
}

bool VisualGraphEditorController::CanConnectPins(
    std::string_view fromNode,
    std::string_view fromPin,
    std::string_view toNode,
    std::string_view toPin,
    std::string* outReason) const {
    if (fromNode.empty() || toNode.empty()) {
        if (outReason) *outReason = "Missing endpoint node";
        return false;
    }
    if (fromNode == toNode) {
        if (outReason) *outReason = "Cannot connect node to itself";
        return false;
    }
    if (!HasNode(fromNode) || !HasNode(toNode)) {
        if (outReason) *outReason = "Unknown node ID";
        return false;
    }
    const std::string fromLow = ToLowerCopy(TrimSv(fromPin));
    const std::string toLow = ToLowerCopy(TrimSv(toPin));

    if (domain_ == VisualGraphDomain::StateMachine) {
        if (fromLow != "out" && fromLow != "0" && fromLow != "transition") {
            if (outReason) *outReason = "Source pin must be an output pin ('Out')";
            return false;
        }
        if (toLow != "in" && toLow != "0" && toLow != "enter") {
            if (outReason) *outReason = "Target pin must be an input pin ('In')";
            return false;
        }
        return true;
    }
    if (domain_ == VisualGraphDomain::BehaviorTree) {
        if (fromLow != "children" && fromLow != "out" && fromLow != "0") {
            if (outReason) *outReason = "Source pin must be an output pin ('Children' or 'Out')";
            return false;
        }
        if (toLow != "parent" && toLow != "in" && toLow != "0") {
            if (outReason) *outReason = "Target pin must be an input pin ('Parent' or 'In')";
            return false;
        }
        const BehaviorTreeNodeSpec* parent = nullptr;
        for (const auto& n : btDoc_.nodes) {
            if (n.id == fromNode) {
                parent = &n;
                break;
            }
        }
        if (!parent || (parent->kind != BtNodeKind::Selector && parent->kind != BtNodeKind::Sequence)) {
            if (outReason) *outReason = "Only Selector or Sequence nodes accept children";
            return false;
        }
        if (HasPathInBt(btDoc_, toNode, fromNode)) {
            if (outReason) *outReason = "Connection would create a cycle";
            return false;
        }
        if (std::find(parent->childIds.begin(), parent->childIds.end(), std::string(toNode)) != parent->childIds.end()) {
            if (outReason) *outReason = "Child already connected";
            return false;
        }
        return true;
    }
    if (fromLow != "out" && fromLow != "0") {
        if (outReason) *outReason = "Source pin must be an output pin ('Out')";
        return false;
    }
    for (const auto& n : shaderDoc_.nodes) {
        if (n.id == fromNode) {
            if (n.op == ShaderNodeOp::PbrMaster) {
                if (outReason) *outReason = "PbrMaster node has no output pins";
                return false;
            }
            break;
        }
    }
    if (HasPathInShader(shaderDoc_, toNode, fromNode)) {
        if (outReason) *outReason = "Connection would create a shader cycle";
        return false;
    }
    if (toLow == "a" || toLow == "ina" || toLow == "albedo" || toLow == "0" ||
        toLow == "b" || toLow == "inb" || toLow == "roughness" || toLow == "1" ||
        toLow == "t" || toLow == "int" || toLow == "alpha" || toLow == "2") {
        for (const auto& n : shaderDoc_.nodes) {
            if (n.id == toNode) {
                if (n.op == ShaderNodeOp::UvCoord || n.op == ShaderNodeOp::TimeScalar ||
                    n.op == ShaderNodeOp::ColorConst || n.op == ShaderNodeOp::FloatConst ||
                    n.op == ShaderNodeOp::Fresnel) {
                    if (outReason) *outReason = "Target node has no input pins";
                    return false;
                }
                if ((n.op == ShaderNodeOp::Add || n.op == ShaderNodeOp::Multiply) &&
                    (toLow == "t" || toLow == "int" || toLow == "alpha" || toLow == "2")) {
                    if (outReason) *outReason = "Node has only A and B inputs";
                    return false;
                }
                return true;
            }
        }
    }
    if (outReason) *outReason = "Unknown target input pin";
    return false;
}

bool VisualGraphEditorController::HasNode(std::string_view nodeId) const noexcept {
    if (domain_ == VisualGraphDomain::StateMachine) {
        for (const auto& s : stateDoc_.states) {
            if (s.id == nodeId) return true;
        }
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        for (const auto& n : btDoc_.nodes) {
            if (n.id == nodeId) return true;
        }
    } else {
        for (const auto& n : shaderDoc_.nodes) {
            if (n.id == nodeId) return true;
        }
    }
    return false;
}

std::string VisualGraphEditorController::AddNode(
    std::string_view kindOrTitle,
    float x,
    float y,
    std::string explicitId) {
    const GraphStateSnapshot before = CaptureSnapshot();
    GraphStateSnapshot after = before;

    std::string newId = explicitId.empty()
        ? GenerateUniqueNodeId(kindOrTitle)
        : SanitizeIdentifier(explicitId, "node");
    if (HasNode(newId)) {
        newId = GenerateUniqueNodeId(newId);
    }

    if (domain_ == VisualGraphDomain::StateMachine) {
        StateNodeSpec spec{};
        spec.id = newId;
        spec.title = kindOrTitle.empty() ? newId : std::string(kindOrTitle);
        spec.x = x;
        spec.y = y;
        spec.isInitial = after.stateDoc.states.empty();
        after.stateDoc.states.push_back(std::move(spec));
        after.nodePositions[newId] = {x, y};
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        BehaviorTreeNodeSpec spec{};
        spec.id = newId;
        spec.x = x;
        spec.y = y;
        const std::size_t colon = kindOrTitle.find(':');
        if (colon != std::string_view::npos) {
            BtNodeKind parsedKind = BtNodeKind::Action;
            (void)TryParseBtKind(kindOrTitle.substr(0u, colon), parsedKind);
            spec.kind = parsedKind;
            spec.hookName = std::string(TrimSv(kindOrTitle.substr(colon + 1u)));
        } else {
            BtNodeKind parsedKind = BtNodeKind::Action;
            if (TryParseBtKind(kindOrTitle, parsedKind)) {
                spec.kind = parsedKind;
                if (parsedKind == BtNodeKind::Action || parsedKind == BtNodeKind::Condition) {
                    spec.hookName = newId;
                }
            } else {
                spec.kind = BtNodeKind::Action;
                spec.hookName = kindOrTitle.empty() ? newId : std::string(kindOrTitle);
            }
        }
        if (after.btDoc.nodes.empty()) {
            after.btDoc.rootNodeId = newId;
        }
        after.btDoc.nodes.push_back(std::move(spec));
        after.nodePositions[newId] = {x, y};
    } else {
        ShaderNodeSpec spec{};
        spec.id = newId;
        ShaderNodeOp parsedOp = ShaderNodeOp::ColorConst;
        (void)TryParseShaderOp(kindOrTitle, parsedOp);
        spec.op = parsedOp;
        if (parsedOp == ShaderNodeOp::FloatConst) {
            spec.values[0] = 0.5f;
            spec.values[1] = 0.5f;
            spec.values[2] = 0.5f;
            spec.values[3] = 1.0f;
        } else if (parsedOp == ShaderNodeOp::Fresnel) {
            spec.values[0] = 3.0f;
            spec.values[1] = 0.0f;
            spec.values[2] = 0.0f;
            spec.values[3] = 1.0f;
        }
        after.shaderDoc.nodes.push_back(std::move(spec));
        after.nodePositions[newId] = {x, y};
    }

    if (!CommitStateChange("Add Graph Node " + newId, before, after)) {
        return {};
    }
    return newId;
}

bool VisualGraphEditorController::RemoveNode(std::string_view nodeId) {
    if (!HasNode(nodeId)) return false;

    const GraphStateSnapshot before = CaptureSnapshot();
    GraphStateSnapshot after = before;

    if (domain_ == VisualGraphDomain::StateMachine) {
        auto& states = after.stateDoc.states;
        bool removedWasInitial = false;
        states.erase(
            std::remove_if(states.begin(), states.end(), [&](const StateNodeSpec& s) {
                if (s.id == nodeId) {
                    removedWasInitial = removedWasInitial || s.isInitial;
                    return true;
                }
                return false;
            }),
            states.end());
        auto& trs = after.stateDoc.transitions;
        trs.erase(
            std::remove_if(trs.begin(), trs.end(), [&](const StateTransitionSpec& tr) {
                return tr.fromStateId == nodeId || tr.toStateId == nodeId;
            }),
            trs.end());
        if (removedWasInitial && !states.empty()) {
            states.front().isInitial = true;
        }
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        auto& nodes = after.btDoc.nodes;
        nodes.erase(
            std::remove_if(nodes.begin(), nodes.end(), [&](const BehaviorTreeNodeSpec& n) {
                return n.id == nodeId;
            }),
            nodes.end());
        for (auto& n : nodes) {
            n.childIds.erase(
                std::remove(n.childIds.begin(), n.childIds.end(), std::string(nodeId)),
                n.childIds.end());
        }
        if (after.btDoc.rootNodeId == nodeId) {
            after.btDoc.rootNodeId = nodes.empty() ? std::string{} : nodes.front().id;
        }
    } else {
        auto& nodes = after.shaderDoc.nodes;
        nodes.erase(
            std::remove_if(nodes.begin(), nodes.end(), [&](const ShaderNodeSpec& n) {
                return n.id == nodeId;
            }),
            nodes.end());
        for (auto& n : nodes) {
            if (n.inputA == nodeId) n.inputA.clear();
            if (n.inputB == nodeId) n.inputB.clear();
            if (n.inputT == nodeId) n.inputT.clear();
        }
    }

    after.nodePositions.erase(std::string(nodeId));
    return CommitStateChange("Remove Graph Node " + std::string(nodeId), before, after);
}

bool VisualGraphEditorController::RemoveNodes(const std::vector<std::string>& nodeIds) {
    if (nodeIds.empty()) return false;
    std::unordered_set<std::string> removeSet;
    for (const auto& id : nodeIds) {
        if (HasNode(id)) removeSet.insert(id);
    }
    if (removeSet.empty()) return false;

    const GraphStateSnapshot before = CaptureSnapshot();
    GraphStateSnapshot after = before;

    if (domain_ == VisualGraphDomain::StateMachine) {
        auto& states = after.stateDoc.states;
        bool removedWasInitial = false;
        states.erase(
            std::remove_if(states.begin(), states.end(), [&](const StateNodeSpec& s) {
                if (removeSet.count(s.id) > 0u) {
                    removedWasInitial = removedWasInitial || s.isInitial;
                    return true;
                }
                return false;
            }),
            states.end());
        auto& trs = after.stateDoc.transitions;
        trs.erase(
            std::remove_if(trs.begin(), trs.end(), [&](const StateTransitionSpec& tr) {
                return removeSet.count(tr.fromStateId) > 0u || removeSet.count(tr.toStateId) > 0u;
            }),
            trs.end());
        if (removedWasInitial && !states.empty()) {
            states.front().isInitial = true;
        }
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        auto& nodes = after.btDoc.nodes;
        nodes.erase(
            std::remove_if(nodes.begin(), nodes.end(), [&](const BehaviorTreeNodeSpec& n) {
                return removeSet.count(n.id) > 0u;
            }),
            nodes.end());
        for (auto& n : nodes) {
            n.childIds.erase(
                std::remove_if(n.childIds.begin(), n.childIds.end(), [&](const std::string& cid) {
                    return removeSet.count(cid) > 0u;
                }),
                n.childIds.end());
        }
        if (removeSet.count(after.btDoc.rootNodeId) > 0u) {
            after.btDoc.rootNodeId = nodes.empty() ? std::string{} : nodes.front().id;
        }
    } else {
        auto& nodes = after.shaderDoc.nodes;
        nodes.erase(
            std::remove_if(nodes.begin(), nodes.end(), [&](const ShaderNodeSpec& n) {
                return removeSet.count(n.id) > 0u;
            }),
            nodes.end());
        for (auto& n : nodes) {
            if (removeSet.count(n.inputA) > 0u) n.inputA.clear();
            if (removeSet.count(n.inputB) > 0u) n.inputB.clear();
            if (removeSet.count(n.inputT) > 0u) n.inputT.clear();
        }
    }

    for (const auto& id : removeSet) {
        after.nodePositions.erase(id);
    }
    return CommitStateChange(
        "Remove " + std::to_string(removeSet.size()) + " Graph Nodes",
        before,
        after);
}

bool VisualGraphEditorController::MoveNode(std::string_view nodeId, float x, float y) {
    if (!HasNode(nodeId)) return false;

    const GraphStateSnapshot before = CaptureSnapshot();
    GraphStateSnapshot after = before;

    if (domain_ == VisualGraphDomain::StateMachine) {
        for (auto& s : after.stateDoc.states) {
            if (s.id == nodeId) {
                s.x = x;
                s.y = y;
                break;
            }
        }
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        for (auto& n : after.btDoc.nodes) {
            if (n.id == nodeId) {
                n.x = x;
                n.y = y;
                break;
            }
        }
    }
    after.nodePositions[std::string(nodeId)] = {x, y};

    return CommitStateChange(
        "Move Graph Node " + std::string(nodeId),
        before,
        after,
        "VisualGraph.MoveNode." + std::string(nodeId));
}

bool VisualGraphEditorController::MoveNodes(
    const std::vector<std::pair<std::string, std::pair<float, float>>>& nodePositions,
    std::string mergeKey) {
    if (nodePositions.empty()) return false;
    const GraphStateSnapshot before = CaptureSnapshot();
    GraphStateSnapshot after = before;
    bool movedAny = false;

    for (const auto& [nodeId, xy] : nodePositions) {
        if (!HasNode(nodeId)) continue;
        if (domain_ == VisualGraphDomain::StateMachine) {
            for (auto& s : after.stateDoc.states) {
                if (s.id == nodeId) {
                    s.x = xy.first;
                    s.y = xy.second;
                    break;
                }
            }
        } else if (domain_ == VisualGraphDomain::BehaviorTree) {
            for (auto& n : after.btDoc.nodes) {
                if (n.id == nodeId) {
                    n.x = xy.first;
                    n.y = xy.second;
                    break;
                }
            }
        }
        after.nodePositions[nodeId] = xy;
        movedAny = true;
    }

    if (!movedAny) return false;
    return CommitStateChange(
        "Move Graph Nodes",
        before,
        after,
        std::move(mergeKey));
}

bool VisualGraphEditorController::ConnectPins(
    std::string_view fromNode,
    std::string_view fromPin,
    std::string_view toNode,
    std::string_view toPin,
    std::string_view label) {
    if (!CanConnectPins(fromNode, fromPin, toNode, toPin, nullptr)) {
        return false;
    }

    const GraphStateSnapshot before = CaptureSnapshot();
    GraphStateSnapshot after = before;

    if (domain_ == VisualGraphDomain::StateMachine) {
        const std::string trigger = label.empty() ? "Trigger" : std::string(label);
        for (auto& tr : after.stateDoc.transitions) {
            if (tr.fromStateId == fromNode && tr.toStateId == toNode && tr.triggerName == trigger) {
                return false;
            }
        }
        after.stateDoc.transitions.push_back(StateTransitionSpec{
            std::string(fromNode),
            std::string(toNode),
            trigger});
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        BehaviorTreeNodeSpec* parent = nullptr;
        for (auto& n : after.btDoc.nodes) {
            if (n.id == fromNode) {
                parent = &n;
                break;
            }
        }
        if (!parent || (parent->kind != BtNodeKind::Selector && parent->kind != BtNodeKind::Sequence)) {
            return false;
        }
        if (HasPathInBt(after.btDoc, toNode, fromNode)) {
            return false; // Prevent cycles
        }
        if (std::find(parent->childIds.begin(), parent->childIds.end(), std::string(toNode)) != parent->childIds.end()) {
            return false;
        }
        parent->childIds.emplace_back(toNode);
    } else {
        if (HasPathInShader(after.shaderDoc, toNode, fromNode)) {
            return false; // Prevent shader DAG cycles
        }
        ShaderNodeSpec* dst = nullptr;
        for (auto& n : after.shaderDoc.nodes) {
            if (n.id == toNode) {
                dst = &n;
                break;
            }
        }
        if (!dst) return false;
        const std::string pinLow = ToLowerCopy(TrimSv(toPin));
        if (pinLow.empty() || pinLow == "a" || pinLow == "ina" || pinLow == "albedo" || pinLow == "0") {
            dst->inputA = std::string(fromNode);
        } else if (pinLow == "b" || pinLow == "inb" || pinLow == "roughness" || pinLow == "1") {
            dst->inputB = std::string(fromNode);
        } else if (pinLow == "t" || pinLow == "int" || pinLow == "alpha" || pinLow == "2") {
            dst->inputT = std::string(fromNode);
        } else {
            return false;
        }
    }

    return CommitStateChange(
        "Connect " + std::string(fromNode) + " -> " + std::string(toNode),
        before,
        after);
}

bool VisualGraphEditorController::DisconnectLink(
    std::string_view fromNode,
    std::string_view toNode,
    std::string_view toPinOrLabel) {
    if (fromNode.empty() || toNode.empty()) return false;

    const GraphStateSnapshot before = CaptureSnapshot();
    GraphStateSnapshot after = before;
    bool changed = false;

    if (domain_ == VisualGraphDomain::StateMachine) {
        auto& trs = after.stateDoc.transitions;
        const std::size_t origSize = trs.size();
        trs.erase(
            std::remove_if(trs.begin(), trs.end(), [&](const StateTransitionSpec& tr) {
                if (tr.fromStateId != fromNode || tr.toStateId != toNode) return false;
                if (!toPinOrLabel.empty() && tr.triggerName != toPinOrLabel) return false;
                return true;
            }),
            trs.end());
        changed = (trs.size() != origSize);
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        for (auto& n : after.btDoc.nodes) {
            if (n.id != fromNode) continue;
            const std::size_t origSize = n.childIds.size();
            n.childIds.erase(
                std::remove(n.childIds.begin(), n.childIds.end(), std::string(toNode)),
                n.childIds.end());
            changed = (n.childIds.size() != origSize);
            break;
        }
    } else {
        const std::string pinLow = ToLowerCopy(TrimSv(toPinOrLabel));
        for (auto& n : after.shaderDoc.nodes) {
            if (n.id != toNode) continue;
            if ((pinLow.empty() || pinLow == "a" || pinLow == "ina" || pinLow == "albedo" || pinLow == "0") &&
                n.inputA == fromNode) {
                n.inputA.clear();
                changed = true;
            }
            if ((pinLow.empty() || pinLow == "b" || pinLow == "inb" || pinLow == "roughness" || pinLow == "1") &&
                n.inputB == fromNode) {
                n.inputB.clear();
                changed = true;
            }
            if ((pinLow.empty() || pinLow == "t" || pinLow == "int" || pinLow == "alpha" || pinLow == "2") &&
                n.inputT == fromNode) {
                n.inputT.clear();
                changed = true;
            }
            break;
        }
    }

    if (!changed) return false;
    return CommitStateChange(
        "Disconnect " + std::string(fromNode) + " -> " + std::string(toNode),
        before,
        after);
}

bool VisualGraphEditorController::SetNodeProperty(
    std::string_view nodeId,
    std::string_view key,
    std::string_view value,
    std::string mergeKey) {
    if (!HasNode(nodeId) || key.empty()) return false;

    const GraphStateSnapshot before = CaptureSnapshot();
    GraphStateSnapshot after = before;
    const std::string keyLow = ToLowerCopy(TrimSv(key));
    bool changed = false;

    if (keyLow == "x" || keyLow == "y") {
        float coord = 0.0f;
        if (!ParseFloatValue(value, coord)) return false;
        const auto cur = GetNodePosition(nodeId, 0u);
        const float nx = (keyLow == "x") ? coord : cur.first;
        const float ny = (keyLow == "y") ? coord : cur.second;
        return MoveNode(nodeId, nx, ny);
    }

    if (domain_ == VisualGraphDomain::StateMachine) {
        StateNodeSpec* target = nullptr;
        for (auto& s : after.stateDoc.states) {
            if (s.id == nodeId) {
                target = &s;
                break;
            }
        }
        if (!target) return false;

        if (keyLow == "title" || keyLow == "label") {
            target->title = std::string(value);
            changed = true;
        } else if (keyLow == "isinitial" || keyLow == "initial") {
            const bool makeInit = ParseBoolValue(value);
            if (makeInit) {
                for (auto& s : after.stateDoc.states) s.isInitial = false;
            }
            target->isInitial = makeInit;
            changed = true;
        } else if (keyLow == "onenterhook" || keyLow == "on_enter" || keyLow == "hookname" || keyLow == "hook") {
            target->onEnterHook = std::string(value);
            changed = true;
        } else if (keyLow == "ontickhook" || keyLow == "on_tick") {
            target->onTickHook = std::string(value);
            changed = true;
        } else if (keyLow == "triggername" || keyLow == "trigger" || keyLow.rfind("trigger:", 0) == 0) {
            const std::string targetTo = (keyLow.rfind("trigger:", 0) == 0)
                ? std::string(key.substr(8u))
                : std::string{};
            for (auto& tr : after.stateDoc.transitions) {
                if (tr.fromStateId == nodeId && (targetTo.empty() || tr.toStateId == targetTo)) {
                    tr.triggerName = std::string(value);
                    changed = true;
                    if (targetTo.empty()) break;
                }
            }
        }
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        BehaviorTreeNodeSpec* target = nullptr;
        for (auto& n : after.btDoc.nodes) {
            if (n.id == nodeId) {
                target = &n;
                break;
            }
        }
        if (!target) return false;

        if (keyLow == "hookname" || keyLow == "hook" || keyLow == "title" || keyLow == "label") {
            target->hookName = std::string(value);
            changed = true;
        } else if (keyLow == "blackboardkey" || keyLow == "bb_key" || keyLow == "blackboard_key") {
            target->blackboardKey = std::string(value);
            changed = true;
        } else if (keyLow == "threshold") {
            float f = 0.5f;
            if (!ParseFloatValue(value, f)) return false;
            target->threshold = f;
            changed = true;
        } else if (keyLow == "kind") {
            BtNodeKind k = BtNodeKind::Action;
            if (!TryParseBtKind(value, k)) return false;
            target->kind = k;
            if (k == BtNodeKind::Condition || k == BtNodeKind::Action) {
                target->childIds.clear();
            }
            changed = true;
        } else if (keyLow == "isinitial" || keyLow == "isroot" || keyLow == "root") {
            if (ParseBoolValue(value)) {
                after.btDoc.rootNodeId = target->id;
                changed = true;
            }
        }
    } else {
        ShaderNodeSpec* target = nullptr;
        for (auto& n : after.shaderDoc.nodes) {
            if (n.id == nodeId) {
                target = &n;
                break;
            }
        }
        if (!target) return false;

        if (keyLow == "color" || keyLow == "rgba") {
            if (!ParseColorValue(value, target->values)) return false;
            changed = true;
        } else if (keyLow == "scalar" || keyLow == "constant" || keyLow == "float" || keyLow == "value" || keyLow == "power") {
            float f = 0.0f;
            if (!ParseFloatValue(value, f)) return false;
            target->values[0] = f;
            changed = true;
        } else if (keyLow == "r" || keyLow == "g" || keyLow == "b" || keyLow == "a") {
            float f = 0.0f;
            if (!ParseFloatValue(value, f)) return false;
            const int idx = (keyLow == "r") ? 0 : (keyLow == "g") ? 1 : (keyLow == "b") ? 2 : 3;
            target->values[idx] = f;
            changed = true;
        } else if (keyLow == "op" || keyLow == "kind") {
            ShaderNodeOp op = ShaderNodeOp::ColorConst;
            if (!TryParseShaderOp(value, op)) return false;
            target->op = op;
            changed = true;
        } else if (keyLow == "materialname" || keyLow == "title" || keyLow == "label") {
            after.shaderDoc.materialName = std::string(value);
            changed = true;
        }
    }

    if (!changed) return false;
    return CommitStateChange(
        "Set Graph Property " + std::string(nodeId) + "." + std::string(key),
        before,
        after,
        std::move(mergeKey));
}

bool VisualGraphEditorController::CompileOutput(
    std::string& outGeneratedCode,
    bool& outIsGlsl,
    std::string* outError) const {
    outGeneratedCode.clear();
    outIsGlsl = false;

    if (domain_ == VisualGraphDomain::StateMachine) {
        if (stateDoc_.states.empty()) {
            if (outError) *outError = "State machine graph has no states";
            return false;
        }
        outGeneratedCode = stateDoc_.EmitRealScriptCode();
        outIsGlsl = false;
        return true;
    }

    if (domain_ == VisualGraphDomain::BehaviorTree) {
        if (btDoc_.nodes.empty()) {
            if (outError) *outError = "Behavior tree graph has no nodes";
            return false;
        }
        if (!HasNode(btDoc_.rootNodeId)) {
            if (outError) *outError = "Behavior tree root node '" + btDoc_.rootNodeId + "' does not exist";
            return false;
        }
        outGeneratedCode = btDoc_.EmitRealScriptCode();
        outIsGlsl = false;
        return true;
    }

    // ShaderGraph: topologically sort dependencies before emitting GLSL 330 fragment shader
    if (shaderDoc_.nodes.empty()) {
        if (outError) *outError = "Shader graph has no nodes";
        return false;
    }

    std::unordered_map<std::string, std::size_t> idToIdx;
    for (std::size_t i = 0; i < shaderDoc_.nodes.size(); ++i) {
        idToIdx[shaderDoc_.nodes[i].id] = i;
    }

    // Validate required inputs for binary/ternary ops
    for (const auto& n : shaderDoc_.nodes) {
        auto requireInput = [&](const std::string& ref, const char* pinName) -> bool {
            if (ref.empty() || idToIdx.find(ref) == idToIdx.end()) {
                if (outError) {
                    *outError = "Shader node '" + n.id + "' is missing valid input '" + pinName + "'";
                }
                return false;
            }
            return true;
        };
        if (n.op == ShaderNodeOp::Multiply || n.op == ShaderNodeOp::Add) {
            if (!requireInput(n.inputA, "A") || !requireInput(n.inputB, "B")) return false;
        } else if (n.op == ShaderNodeOp::Lerp) {
            if (!requireInput(n.inputA, "A") || !requireInput(n.inputB, "B") || !requireInput(n.inputT, "T")) {
                return false;
            }
        } else if (n.op == ShaderNodeOp::PbrMaster) {
            if (!n.inputA.empty() && idToIdx.find(n.inputA) == idToIdx.end()) {
                if (outError) *outError = "PbrMaster Albedo input '" + n.inputA + "' does not exist";
                return false;
            }
            if (!n.inputB.empty() && idToIdx.find(n.inputB) == idToIdx.end()) {
                if (outError) *outError = "PbrMaster Roughness input '" + n.inputB + "' does not exist";
                return false;
            }
        }
    }

    // DFS topological sort (0=unvisited, 1=visiting, 2=done)
    std::vector<int> visitState(shaderDoc_.nodes.size(), 0);
    std::vector<std::size_t> sortedIndices;
    sortedIndices.reserve(shaderDoc_.nodes.size());
    bool hasCycle = false;

    std::function<void(std::size_t)> dfs = [&](std::size_t idx) {
        if (hasCycle || visitState[idx] == 2) return;
        if (visitState[idx] == 1) {
            hasCycle = true;
            return;
        }
        visitState[idx] = 1;
        const auto& n = shaderDoc_.nodes[idx];
        const std::string* deps[3] = {&n.inputA, &n.inputB, &n.inputT};
        for (const std::string* dep : deps) {
            if (!dep->empty()) {
                if (const auto it = idToIdx.find(*dep); it != idToIdx.end()) {
                    dfs(it->second);
                }
            }
        }
        visitState[idx] = 2;
        sortedIndices.push_back(idx);
    };

    for (std::size_t i = 0; i < shaderDoc_.nodes.size(); ++i) {
        if (visitState[i] == 0) dfs(i);
    }
    if (hasCycle) {
        if (outError) *outError = "Cycle detected in shader graph";
        return false;
    }

    ShaderGraphDocument sortedDoc = shaderDoc_;
    sortedDoc.nodes.clear();
    sortedDoc.nodes.reserve(sortedIndices.size());
    for (const std::size_t idx : sortedIndices) {
        sortedDoc.nodes.push_back(shaderDoc_.nodes[idx]);
    }

    outGeneratedCode = sortedDoc.EmitGlslFragmentShader();
    outIsGlsl = true;
    return true;
}

bool VisualGraphEditorController::SetActiveRuntimeStateOrNode(std::string_view activeStateOrNodeId) {
    const std::string prevPrimary = lastPrimaryRuntimeNodeId_;
    activeRuntimeNodeIds_.clear();
    hotRuntimeLinkKeys_.clear();
    if (activeStateOrNodeId.empty() || domain_ == VisualGraphDomain::ShaderGraph) {
        return false;
    }

    if (domain_ == VisualGraphDomain::StateMachine) {
        std::string matchedId;
        for (const auto& s : stateDoc_.states) {
            if (s.id == activeStateOrNodeId || s.title == activeStateOrNodeId) {
                matchedId = s.id;
                break;
            }
        }
        if (matchedId.empty()) return false;
        activeRuntimeNodeIds_.insert(matchedId);
        if (!prevPrimary.empty() && prevPrimary != matchedId) {
            for (const auto& tr : stateDoc_.transitions) {
                if (tr.fromStateId == prevPrimary && tr.toStateId == matchedId) {
                    hotRuntimeLinkKeys_.insert(MakeLinkKey(tr.fromStateId, tr.toStateId));
                }
            }
        }
        lastPrimaryRuntimeNodeId_ = matchedId;
        return true;
    }

    std::string matchedNodeId;
    for (const auto& n : btDoc_.nodes) {
        if (n.id == activeStateOrNodeId || (!n.hookName.empty() && n.hookName == activeStateOrNodeId)) {
            matchedNodeId = n.id;
            break;
        }
    }
    if (matchedNodeId.empty()) return false;

    activeRuntimeNodeIds_.insert(matchedNodeId);
    std::string cur = matchedNodeId;
    std::unordered_set<std::string> guard;
    while (guard.insert(cur).second) {
        std::string parentId;
        for (const auto& n : btDoc_.nodes) {
            if (std::find(n.childIds.begin(), n.childIds.end(), cur) != n.childIds.end()) {
                parentId = n.id;
                break;
            }
        }
        if (parentId.empty()) break;
        activeRuntimeNodeIds_.insert(parentId);
        hotRuntimeLinkKeys_.insert(MakeLinkKey(parentId, cur));
        cur = parentId;
    }
    lastPrimaryRuntimeNodeId_ = matchedNodeId;
    return true;
}

void VisualGraphEditorController::ClearLivePieHighlight() noexcept {
    activeRuntimeNodeIds_.clear();
    hotRuntimeLinkKeys_.clear();
    lastPrimaryRuntimeNodeId_.clear();
}

bool VisualGraphEditorController::RenderShaderPreviewRgba(
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t>& outRgba,
    float elapsedTimeSeconds,
    float yawDegrees,
    std::string* outError) const {
    (void)elapsedTimeSeconds;
    if (domain_ != VisualGraphDomain::ShaderGraph) {
        if (outError) *outError = "RenderShaderPreviewRgba requires a ShaderGraph domain";
        return false;
    }
    if (width == 0u || height == 0u) return false;

    std::string glsl;
    bool isGlsl = false;
    if (!CompileOutput(glsl, isGlsl, outError) || !isGlsl) {
        return false;
    }

    float baseRgb[3] = {0.75f, 0.80f, 0.88f};
    float roughness = 0.45f;
    ExtractPreviewPbrColors(baseRgb, roughness);

    outRgba.assign(static_cast<std::size_t>(width) * height * 4u, 0u);
    const float cx = static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(height) * 0.5f;
    const float radius = std::min(cx, cy) * 0.78f;
    const float yawRad = yawDegrees * (3.14159265f / 180.0f);
    const float lx = -0.55f * std::cos(yawRad) - 0.52f * std::sin(yawRad);
    const float ly = 0.65f;
    const float lz = 0.52f * std::cos(yawRad) - 0.55f * std::sin(yawRad);
    const float specPow = std::max(4.0f, (1.05f - roughness) * 64.0f);

    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::size_t off = (static_cast<std::size_t>(y) * width + x) * 4u;
            const float nx = (static_cast<float>(x) + 0.5f - cx) / radius;
            const float ny = (cy - (static_cast<float>(y) + 0.5f)) / radius;
            const float r2 = nx * nx + ny * ny;
            if (r2 <= 1.0f) {
                const float nz = std::sqrt(std::max(0.0f, 1.0f - r2));
                const float ndotl = std::max(0.0f, nx * lx + ny * ly + nz * lz);
                const float hx = lx * 0.5f;
                const float hy = ly * 0.5f;
                const float hz = (lz + 1.0f) * 0.5f;
                const float hLen = std::sqrt(hx * hx + hy * hy + hz * hz);
                const float ndoth = hLen > 1e-4f ? std::max(0.0f, (nx * hx + ny * hy + nz * hz) / hLen) : 0.0f;
                const float spec = std::pow(ndoth, specPow) * (1.0f - roughness * 0.6f);
                const float lit = 0.16f + 0.88f * ndotl;
                outRgba[off + 0u] = static_cast<std::uint8_t>(std::clamp((baseRgb[0] * lit + spec) * 255.0f, 0.0f, 255.0f));
                outRgba[off + 1u] = static_cast<std::uint8_t>(std::clamp((baseRgb[1] * lit + spec) * 255.0f, 0.0f, 255.0f));
                outRgba[off + 2u] = static_cast<std::uint8_t>(std::clamp((baseRgb[2] * lit + spec) * 255.0f, 0.0f, 255.0f));
                outRgba[off + 3u] = 255u;
            } else {
                outRgba[off + 0u] = 16u;
                outRgba[off + 1u] = 20u;
                outRgba[off + 2u] = 28u;
                outRgba[off + 3u] = 255u;
            }
        }
    }
    return true;
}

VisualGraphEditorController::GraphStateSnapshot VisualGraphEditorController::CaptureSnapshot() const {
    GraphStateSnapshot snap{};
    snap.domain = domain_;
    snap.stateDoc = stateDoc_;
    snap.btDoc = btDoc_;
    snap.shaderDoc = shaderDoc_;
    snap.nodePositions = nodePositions_;
    return snap;
}

void VisualGraphEditorController::RestoreSnapshot(const GraphStateSnapshot& snap) {
    domain_ = snap.domain;
    stateDoc_ = snap.stateDoc;
    btDoc_ = snap.btDoc;
    shaderDoc_ = snap.shaderDoc;
    nodePositions_ = snap.nodePositions;
}

bool VisualGraphEditorController::CommitStateChange(
    std::string description,
    const GraphStateSnapshot& beforeSnap,
    const GraphStateSnapshot& afterSnap,
    std::string mergeKey) {
    return transactionBus_.Commit(std::make_unique<GraphSnapshotCommand<GraphStateSnapshot>>(
        std::move(description),
        beforeSnap,
        afterSnap,
        [this](const GraphStateSnapshot& s) { RestoreSnapshot(s); },
        std::move(mergeKey)));
}

std::string VisualGraphEditorController::GenerateUniqueNodeId(std::string_view baseHint) const {
    const std::string prefix = SanitizeIdentifier(
        baseHint,
        domain_ == VisualGraphDomain::StateMachine
            ? "State"
            : (domain_ == VisualGraphDomain::BehaviorTree ? "bt_node" : "node"));
    if (!HasNode(prefix)) {
        return prefix;
    }
    for (int i = 1; i < 100000; ++i) {
        const std::string candidate = prefix + "_" + std::to_string(i);
        if (!HasNode(candidate)) {
            return candidate;
        }
    }
    return prefix + "_x";
}

std::pair<float, float> VisualGraphEditorController::GetNodePosition(
    std::string_view nodeId,
    std::size_t fallbackIndex) const noexcept {
    if (const auto it = nodePositions_.find(std::string(nodeId)); it != nodePositions_.end()) {
        return it->second;
    }
    const float col = static_cast<float>(fallbackIndex % 4u);
    const float row = static_cast<float>(fallbackIndex / 4u);
    return {60.0f + col * 210.0f, 60.0f + row * 130.0f};
}

void VisualGraphEditorController::SyncPositionsFromDocs() {
    if (domain_ == VisualGraphDomain::StateMachine) {
        for (const auto& s : stateDoc_.states) {
            nodePositions_[s.id] = {s.x, s.y};
        }
    } else if (domain_ == VisualGraphDomain::BehaviorTree) {
        for (std::size_t i = 0; i < btDoc_.nodes.size(); ++i) {
            const auto& n = btDoc_.nodes[i];
            if (nodePositions_.find(n.id) == nodePositions_.end()) {
                nodePositions_[n.id] = {n.x, n.y};
            }
        }
    } else {
        for (std::size_t i = 0; i < shaderDoc_.nodes.size(); ++i) {
            const auto& n = shaderDoc_.nodes[i];
            if (nodePositions_.find(n.id) == nodePositions_.end()) {
                nodePositions_[n.id] = GetNodePosition(n.id, i);
            }
        }
    }
}

void VisualGraphEditorController::ParsePositionComments(std::string_view text) {
    std::size_t pos = 0u;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line = (nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? text.size() + 1u : nl + 1u;
        line = TrimSv(line);
        if (line.rfind("# @node-pos ", 0) != 0) continue;
        const std::string id = ExtractQuotedAttr(line, "id");
        const std::size_t pp = line.find("pos=");
        if (id.empty() || pp == std::string_view::npos) continue;
        std::string_view rest = line.substr(pp + 4u);
        const std::size_t sp = rest.find(' ');
        if (sp != std::string_view::npos) rest = rest.substr(0u, sp);
        const std::size_t cm = rest.find(',');
        if (cm == std::string_view::npos) continue;
        float px = 0.0f, py = 0.0f;
        if (ParseFloatValue(rest.substr(0u, cm), px) && ParseFloatValue(rest.substr(cm + 1u), py)) {
            nodePositions_[id] = {px, py};
        }
    }
}

void VisualGraphEditorController::ExtractPreviewPbrColors(float (&outBaseRgb)[3], float& outRoughness) const noexcept {
    std::unordered_map<std::string, const ShaderNodeSpec*> byId;
    const ShaderNodeSpec* master = nullptr;
    for (const auto& n : shaderDoc_.nodes) {
        byId[n.id] = &n;
        if (n.op == ShaderNodeOp::PbrMaster) master = &n;
    }

    auto evalNodeColor = [&](const std::string& startId, float (&outRgb)[3], int depth, auto&& self) -> bool {
        if (startId.empty() || depth > 16) return false;
        const auto it = byId.find(startId);
        if (it == byId.end()) return false;
        const ShaderNodeSpec* n = it->second;
        switch (n->op) {
        case ShaderNodeOp::ColorConst:
            outRgb[0] = n->values[0];
            outRgb[1] = n->values[1];
            outRgb[2] = n->values[2];
            return true;
        case ShaderNodeOp::FloatConst:
            outRgb[0] = outRgb[1] = outRgb[2] = n->values[0];
            return true;
        case ShaderNodeOp::Add: {
            float a[3]{}, b[3]{};
            const bool ha = self(n->inputA, a, depth + 1, self);
            const bool hb = self(n->inputB, b, depth + 1, self);
            outRgb[0] = std::clamp(a[0] + b[0], 0.0f, 1.0f);
            outRgb[1] = std::clamp(a[1] + b[1], 0.0f, 1.0f);
            outRgb[2] = std::clamp(a[2] + b[2], 0.0f, 1.0f);
            return ha || hb;
        }
        case ShaderNodeOp::Multiply: {
            float a[3] = {1.0f, 1.0f, 1.0f}, b[3] = {1.0f, 1.0f, 1.0f};
            const bool ha = self(n->inputA, a, depth + 1, self);
            const bool hb = self(n->inputB, b, depth + 1, self);
            outRgb[0] = std::clamp(a[0] * b[0], 0.0f, 1.0f);
            outRgb[1] = std::clamp(a[1] * b[1], 0.0f, 1.0f);
            outRgb[2] = std::clamp(a[2] * b[2], 0.0f, 1.0f);
            return ha || hb;
        }
        case ShaderNodeOp::Lerp: {
            float a[3] = {0.5f, 0.5f, 0.5f}, b[3] = {0.5f, 0.5f, 0.5f}, t[3] = {0.5f, 0.5f, 0.5f};
            (void)self(n->inputA, a, depth + 1, self);
            (void)self(n->inputB, b, depth + 1, self);
            (void)self(n->inputT, t, depth + 1, self);
            const float alpha = std::clamp(t[0], 0.0f, 1.0f);
            outRgb[0] = a[0] + (b[0] - a[0]) * alpha;
            outRgb[1] = a[1] + (b[1] - a[1]) * alpha;
            outRgb[2] = a[2] + (b[2] - a[2]) * alpha;
            return true;
        }
        case ShaderNodeOp::Fresnel:
            outRgb[0] = outRgb[1] = outRgb[2] = 0.25f;
            return true;
        default:
            return false;
        }
    };

    if (master) {
        float rgb[3] = {0.8f, 0.8f, 0.8f};
        if (evalNodeColor(master->inputA, rgb, 0, evalNodeColor)) {
            outBaseRgb[0] = rgb[0];
            outBaseRgb[1] = rgb[1];
            outBaseRgb[2] = rgb[2];
        }
        float rough[3] = {0.5f, 0.5f, 0.5f};
        if (evalNodeColor(master->inputB, rough, 0, evalNodeColor)) {
            outRoughness = std::clamp(rough[0], 0.05f, 1.0f);
        }
    }
}

} // namespace aero_studio
