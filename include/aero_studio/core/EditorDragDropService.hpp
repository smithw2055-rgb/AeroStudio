#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

enum class DragPayloadKind : std::uint8_t {
    None = 0,
    Entity = 1,
    Asset = 2,
    Component = 3,
    DockTab = 4,
    GraphNode = 5,
    XamlControl = 6,
};

enum class DragDropTargetKind : std::uint8_t {
    Unknown = 0,
    OutlinerEntity = 1,
    OutlinerRoot = 2,
    Viewport = 3,
    Inspector = 4,
    ContentDrawerFolder = 5,
    DockZone = 6,
    GraphCanvas = 7,
    XamlCanvas = 8,
    SequencerTimeline = 9,
};

struct DragPayload {
    DragPayloadKind kind = DragPayloadKind::None;
    std::string sourcePane;
    std::vector<std::uint64_t> entityIds;
    std::vector<std::string> assetPaths;
    std::vector<std::string> assetGuids;
    std::string assetKind;  // "Prefab", "Gltf", "Material", "Script", "Texture", "Audio", "Sprite", "SpriteSlice"
    std::string identifier; // Component name, DockPane id, GraphNode kind, XamlControl kind
    std::string label;
};

struct DragSessionState {
    bool active = false;
    DragPayload payload{};
    DragDropTargetKind targetKind = DragDropTargetKind::Unknown;
    std::string targetPane;
    std::uint64_t targetEntityId = 0;
    std::string targetPath;
    bool dropAllowed = false;
    std::string rejectReason;
};

class EditorDragDropService {
public:
    using CustomValidatorFn = std::function<bool(
        const DragPayload& payload,
        DragDropTargetKind targetKind,
        std::uint64_t targetEntityId,
        std::string_view targetPath,
        std::string& outRejectReason)>;

    void SetCustomValidator(CustomValidatorFn validator);
    bool BeginDrag(DragPayload payload);
    bool UpdateTarget(
        DragDropTargetKind targetKind,
        std::string targetPane,
        std::uint64_t targetEntityId = 0,
        std::string targetPath = {});
    [[nodiscard]] bool CanDrop() const noexcept { return state_.active && state_.dropAllowed; }
    bool CommitDrop(DragPayload* outCommittedPayload = nullptr, DragSessionState* outFinalState = nullptr);
    void CancelDrag() noexcept;

    [[nodiscard]] static std::string NormalizeAssetKind(std::string_view rawKind);

    [[nodiscard]] bool IsActive() const noexcept { return state_.active; }
    [[nodiscard]] const DragSessionState& State() const noexcept { return state_; }

private:
    [[nodiscard]] bool ValidateTarget(
        const DragPayload& payload,
        DragDropTargetKind targetKind,
        std::uint64_t targetEntityId,
        std::string_view targetPath,
        std::string& outRejectReason) const;

    CustomValidatorFn customValidator_;
    DragSessionState state_{};
};

} // namespace aero_studio
