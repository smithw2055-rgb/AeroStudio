#include "aero_studio/core/EditorDragDropService.hpp"

#include <algorithm>
#include <filesystem>

namespace aero_studio {

namespace {

[[nodiscard]] std::string NormalizeSlash(std::string_view p) {
    std::string out(p);
    for (char& ch : out) {
        if (ch == '\\') ch = '/';
    }
    while (out.size() > 1u && out.back() == '/') {
        out.pop_back();
    }
    return out;
}

[[nodiscard]] std::string NormalizeFolderTarget(std::string_view p) {
    std::string out = NormalizeSlash(p);
    if (out.empty() || out == "/" || out == "." || out == "Assets" || out == "assets") {
        return ".";
    }
    return out;
}

[[nodiscard]] std::string ToLowerAsciiStr(std::string_view sv) {
    std::string out(sv);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

[[nodiscard]] bool IsSpriteSliceInspectorSlotCompatible(std::string_view targetPath) {
    if (targetPath.empty()) return true;
    const std::string low = ToLowerAsciiStr(targetPath);
    return low.find("texture") != std::string::npos ||
           low.find("sprite") != std::string::npos ||
           low.find("slice") != std::string::npos ||
           low.find("tileset") != std::string::npos ||
           low.find("image") != std::string::npos ||
           low.find("source") != std::string::npos;
}

} // namespace

std::string EditorDragDropService::NormalizeAssetKind(std::string_view rawKind) {
    if (rawKind.empty()) return {};
    const std::string low = ToLowerAsciiStr(rawKind);
    if (low == "prefab") return "Prefab";
    if (low == "scene") return "Scene";
    if (low == "gltf" || low == "glb" || low == "mesh") return "Gltf";
    if (low == "material" || low == "mat") return "Material";
    if (low == "tileset" || low == "atileset") return "TileSet";
    if (low == "script" || low == "rs") return "Script";
    if (low == "tex" || low == "texture") return "Texture";
    if (low == "spriteslice" || low == "sprite_slice" || low == "slice") return "SpriteSlice";
    if (low == "sprite") return "Sprite";
    if (low == "audio" || low == "wav") return "Audio";
    if (low == "seq" || low == "sequencer") return "Sequencer";
    if (low == "motion" || low == "anim2d" || low == "amob" || low == "riv" || low == "rive") return "Motion";
    if (low == "aprefab") return "Prefab";
    if (low == "xaml") return "XAML";
    if (low == "graph") return "Graph";
    if (low == "data") return "Data";
    return std::string(rawKind);
}

void EditorDragDropService::SetCustomValidator(CustomValidatorFn validator) {
    customValidator_ = std::move(validator);
}

bool EditorDragDropService::BeginDrag(DragPayload payload) {
    if (payload.kind == DragPayloadKind::None) {
        return false;
    }
    if (payload.kind == DragPayloadKind::Entity && payload.entityIds.empty()) {
        return false;
    }
    if (payload.kind == DragPayloadKind::Asset &&
        payload.assetPaths.empty() &&
        payload.assetGuids.empty() &&
        !(NormalizeAssetKind(payload.assetKind) == "SpriteSlice" && !payload.identifier.empty())) {
        return false;
    }
    if ((payload.kind == DragPayloadKind::Component ||
         payload.kind == DragPayloadKind::DockTab ||
         payload.kind == DragPayloadKind::GraphNode ||
         payload.kind == DragPayloadKind::XamlControl) &&
        payload.identifier.empty()) {
        return false;
    }

    payload.assetKind = NormalizeAssetKind(payload.assetKind);
    state_ = DragSessionState{};
    state_.active = true;
    state_.payload = std::move(payload);
    return true;
}

bool EditorDragDropService::UpdateTarget(
    DragDropTargetKind targetKind,
    std::string targetPane,
    std::uint64_t targetEntityId,
    std::string targetPath) {
    if (!state_.active) {
        return false;
    }
    state_.targetKind = targetKind;
    state_.targetPane = std::move(targetPane);
    state_.targetEntityId = targetEntityId;
    state_.targetPath = std::move(targetPath);
    state_.rejectReason.clear();
    state_.dropAllowed = ValidateTarget(
        state_.payload,
        state_.targetKind,
        state_.targetEntityId,
        state_.targetPath,
        state_.rejectReason);
    return state_.dropAllowed;
}

bool EditorDragDropService::CommitDrop(DragPayload* outCommittedPayload, DragSessionState* outFinalState) {
    if (!state_.active || !state_.dropAllowed) {
        return false;
    }
    if (outCommittedPayload) {
        *outCommittedPayload = state_.payload;
    }
    if (outFinalState) {
        *outFinalState = state_;
    }
    state_ = DragSessionState{};
    return true;
}

void EditorDragDropService::CancelDrag() noexcept {
    state_ = DragSessionState{};
}

bool EditorDragDropService::ValidateTarget(
    const DragPayload& payload,
    DragDropTargetKind targetKind,
    std::uint64_t targetEntityId,
    std::string_view targetPath,
    std::string& outRejectReason) const {
    bool allowed = false;
    switch (payload.kind) {
    case DragPayloadKind::None:
        outRejectReason = "Empty drag payload";
        return false;

    case DragPayloadKind::Entity:
        if (targetKind == DragDropTargetKind::SequencerTimeline) {
            allowed = payload.entityIds.size() == 1u && payload.entityIds.front() != 0u;
            if (!allowed) outRejectReason = "Drag one scene entity to bind a Sequencer track";
        } else if (targetKind == DragDropTargetKind::OutlinerRoot) {
            allowed = true;
        } else if (targetKind == DragDropTargetKind::OutlinerEntity) {
            if (targetEntityId == 0u) {
                outRejectReason = "Invalid target entity";
                return false;
            }
            if (std::find(payload.entityIds.begin(), payload.entityIds.end(), targetEntityId) != payload.entityIds.end()) {
                outRejectReason = "Cannot reparent entity onto itself";
                return false;
            }
            allowed = true;
        } else if (targetKind == DragDropTargetKind::Inspector) {
            if (targetPath.empty()) {
                outRejectReason = "Target Inspector slot is required";
                return false;
            }
            allowed = true;
        } else if (targetKind == DragDropTargetKind::ContentDrawerFolder) {
            if (targetPath.empty()) {
                outRejectReason = "Target folder path is empty";
                return false;
            }
            allowed = true;
        } else {
            outRejectReason = "Entity can only drop onto Outliner, Inspector, Content Drawer, or Sequencer";
            return false;
        }
        break;

    case DragPayloadKind::Asset: {
        const std::string kind = NormalizeAssetKind(payload.assetKind);
        if (targetKind == DragDropTargetKind::Viewport) {
            allowed = kind.empty() ||
                      kind == "Prefab" ||
                      kind == "Scene" ||
                      kind == "Gltf" ||
                      kind == "Material" ||
                      kind == "Texture" ||
                      kind == "Sprite" ||
                      kind == "SpriteSlice" ||
                      kind == "Script" ||
                      kind == "Motion" ||
                      kind == "XAML" ||
                      kind == "Audio" ||
                      kind == "Sequencer";
            if (!allowed) outRejectReason = "Unsupported asset kind for Viewport drop";
        } else if (targetKind == DragDropTargetKind::GraphCanvas) {
            allowed = (kind == "Graph");
            if (!allowed) outRejectReason = "Unsupported asset kind for GraphCanvas drop";
        } else if (targetKind == DragDropTargetKind::Inspector) {
            if (kind == "SpriteSlice") {
                allowed = IsSpriteSliceInspectorSlotCompatible(targetPath);
                if (!allowed) outRejectReason = "SpriteSlice requires a TexturePath or SliceName slot";
            } else if (kind == "TileSet") {
                const std::string slot = ToLowerAsciiStr(targetPath);
                allowed = slot == "tilemap:tileset" ||
                          slot == "tilemapgrid/tilesetpath" ||
                          slot == "tilemaplayer/tilesetpath" ||
                          slot == "tilemap2d/tilesetpath";
                if (!allowed) outRejectReason = "TileSet requires a Tilemap TileSet slot";
            } else {
                allowed = kind.empty() ||
                          kind == "Material" ||
                          kind == "Script" ||
                          kind == "Texture" ||
                          kind == "Sprite" ||
                          kind == "Audio" ||
                          kind == "Gltf" ||
                          kind == "Graph" ||
                          kind == "Prefab" ||
                          kind == "Scene" ||
                          kind == "Sequencer" ||
                          kind == "Motion" ||
                          kind == "XAML";
                if (!allowed) outRejectReason = "Unsupported asset kind for Inspector drop";
            }
        } else if (targetKind == DragDropTargetKind::OutlinerRoot) {
            allowed = kind.empty() ||
                      kind == "Prefab" ||
                      kind == "Scene" ||
                      kind == "Gltf" ||
                      kind == "Texture" ||
                      kind == "Sprite" ||
                      kind == "SpriteSlice" ||
                      kind == "Script" ||
                      kind == "Motion" ||
                      kind == "XAML" ||
                      kind == "Audio" ||
                      kind == "Sequencer";
            if (!allowed) outRejectReason = "Unsupported asset kind for Outliner root drop";
        } else if (targetKind == DragDropTargetKind::OutlinerEntity) {
            if (targetEntityId == 0u) {
                outRejectReason = "Target entity is required";
                return false;
            }
            allowed = kind.empty() ||
                      kind == "Script" ||
                      kind == "Material" ||
                      kind == "Prefab" ||
                      kind == "Scene" ||
                      kind == "Gltf" ||
                      kind == "Texture" ||
                      kind == "Sprite" ||
                      kind == "SpriteSlice" ||
                      kind == "Motion" ||
                      kind == "XAML" ||
                      kind == "Audio" ||
                      kind == "Sequencer";
            if (!allowed) outRejectReason = "Unsupported asset kind for Entity drop";
        } else if (targetKind == DragDropTargetKind::ContentDrawerFolder) {
            if (targetPath.empty()) {
                outRejectReason = "Target folder path is empty";
                return false;
            }
            const std::string normTarget = NormalizeFolderTarget(targetPath);
            allowed = true;
            for (const auto& ap : payload.assetPaths) {
                const auto parentU8 = std::filesystem::u8path(ap.begin(), ap.end()).parent_path().generic_u8string();
                const std::string rawParent = NormalizeSlash(std::string(reinterpret_cast<const char*>(parentU8.data()), parentU8.size()));
                const std::string normParent = rawParent.empty() ? std::string(".") : rawParent;
                const std::string normAp = NormalizeSlash(ap);
                if (normParent == normTarget || normAp == normTarget) {
                    allowed = false;
                    outRejectReason = "Asset is already in target folder";
                    break;
                }
            }
        } else {
            outRejectReason = "Unsupported drop target for Asset";
            return false;
        }
        break;
    }

    case DragPayloadKind::Component:
        if (targetKind == DragDropTargetKind::OutlinerEntity) {
            allowed = (targetEntityId != 0u);
            if (!allowed) outRejectReason = "Target entity is required";
        } else if (targetKind == DragDropTargetKind::Inspector) {
            allowed = true;
        } else {
            outRejectReason = "Component can only drop onto Entity or Inspector";
            return false;
        }
        break;

    case DragPayloadKind::DockTab:
        allowed = (targetKind == DragDropTargetKind::DockZone && !payload.identifier.empty());
        if (!allowed) outRejectReason = "DockTab can only drop onto DockZone";
        break;

    case DragPayloadKind::GraphNode:
        allowed = (targetKind == DragDropTargetKind::GraphCanvas);
        if (!allowed) outRejectReason = "GraphNode can only drop onto GraphCanvas";
        break;

    case DragPayloadKind::XamlControl:
        allowed = (targetKind == DragDropTargetKind::XamlCanvas);
        if (!allowed) outRejectReason = "XamlControl can only drop onto XamlCanvas";
        break;
    }

    if (!allowed) return false;
    if (customValidator_) {
        std::string customReason;
        if (!customValidator_(payload, targetKind, targetEntityId, targetPath, customReason)) {
            outRejectReason = customReason.empty() ? std::string("Rejected by custom validator") : std::move(customReason);
            return false;
        }
    }
    return true;
}

} // namespace aero_studio
