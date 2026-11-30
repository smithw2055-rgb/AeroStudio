#pragma once

#include "realscript/tooling/Json.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace aero_studio {

using EditorCommandExtraValue = std::variant<bool, std::int64_t, double, std::string>;

struct EditorCommandPayload {
    std::uint64_t entityId = 0;
    std::uint64_t parentEntityId = 0;
    std::vector<std::uint64_t> entityIds;

    std::string propPath;
    std::string valueKind = "float";
    int editPhase = 1;
    float floatVal = 0.0f;
    bool boolVal = false;
    std::string textPayload;
    std::string xamlPayload;
    std::string assetPath;
    std::string componentName;
    std::string signalName;

    float pointerX = 0.0f;
    float pointerY = 0.0f;
    float rectX0 = 0.0f;
    float rectY0 = 0.0f;
    float rectX1 = 0.0f;
    float rectY1 = 0.0f;
    int button = 0;
    int modifiers = 0;
    float wheelDelta = 0.0f;
    std::uint16_t keyCode = 0;
    std::string inputAction;

    int codeLine = 0;
    int codeCol = 0;
    int rewindIndex = 0;
    float sequencerTime = 0.0f;
    int breakpointLine = 0;
    std::string breakpointLines;
    std::string watchExpr;
    int dapPort = 4711;

    std::string projectName;
    std::string projectDir;
    std::string startupScene;
    bool useOfpa = false;
    int physicsLayerIndex = -1;
    std::string physicsLayerName;
    std::string newInputAction;
    std::string newInputKeys;

    std::string graphNodeKind;
    std::string graphNodeId;
    std::string graphFromNode;
    std::string graphToNode;
    std::string graphFromPin;
    std::string graphToPin;
    std::string graphLinkLabel;

    float xamlClickX = 0.0f;
    float xamlClickY = 0.0f;
    float xamlResizeDx = 0.0f;
    float xamlResizeDy = 0.0f;
    int xamlHandleIndex = 7;

    std::unordered_map<std::string, EditorCommandExtraValue> extras;

    void SetExtraString(std::string key, std::string value);
    void SetExtraBool(std::string key, bool value);
    void SetExtraInt(std::string key, std::int64_t value);
    void SetExtraDouble(std::string key, double value);

    [[nodiscard]] std::string GetExtraString(std::string_view key, std::string_view fallback = {}) const;
    [[nodiscard]] bool GetExtraBool(std::string_view key, bool fallback = false) const;
    [[nodiscard]] std::int64_t GetExtraInt(std::string_view key, std::int64_t fallback = 0) const;
    [[nodiscard]] double GetExtraDouble(std::string_view key, double fallback = 0.0) const;

    [[nodiscard]] static bool FromJson(const realscript::tooling::Json& obj, EditorCommandPayload& outPayload);
    [[nodiscard]] realscript::tooling::Json ToJson() const;

    [[nodiscard]] std::string EncodeKeyValue() const;
    [[nodiscard]] static bool DecodeKeyValue(std::string_view encoded, EditorCommandPayload& outPayload);
};

using EditorCommandHandler = std::function<bool(const EditorCommandPayload&)>;
using EditorCommandPrefixHandler = std::function<bool(std::string_view commandId, const EditorCommandPayload&)>;

class EditorCommandBus {
public:
    void RegisterHandler(std::string commandId, EditorCommandHandler handler);
    void RegisterPrefixHandler(std::string prefix, EditorCommandPrefixHandler handler);
    bool UnregisterHandler(std::string_view commandId);
    bool UnregisterPrefixHandler(std::string_view prefix);
    [[nodiscard]] bool HasHandler(std::string_view commandId) const;

    bool Dispatch(std::string_view commandId, const EditorCommandPayload& payload = {});
    void Enqueue(std::string commandId, EditorCommandPayload payload = {});
    std::size_t EnqueueFromJsonArray(std::string_view jsonText, std::string* outError = nullptr);
    std::size_t FlushQueue();

    [[nodiscard]] std::size_t PendingCount() const noexcept { return queue_.size(); }
    void ClearQueue() noexcept { queue_.clear(); }
    [[nodiscard]] std::vector<std::string> RegisteredCommandIds() const;
    [[nodiscard]] std::uint64_t DispatchedCount() const noexcept { return dispatchedCount_; }

private:
    struct QueuedCommand {
        std::string commandId;
        EditorCommandPayload payload;
    };

    std::unordered_map<std::string, EditorCommandHandler> handlers_;
    std::vector<std::pair<std::string, EditorCommandPrefixHandler>> prefixHandlers_;
    std::vector<QueuedCommand> queue_;
    std::uint64_t dispatchedCount_ = 0u;
};

} // namespace aero_studio
