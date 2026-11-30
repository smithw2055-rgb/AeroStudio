#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace aero_studio::bridge {

namespace {

FieldKind ParseFieldKind(std::string_view s) noexcept {
    if (s == "Bool") return FieldKind::Bool;
    if (s == "Int") return FieldKind::Int;
    if (s == "Float") return FieldKind::Float;
    if (s == "Enum") return FieldKind::Enum;
    if (s == "Vector2") return FieldKind::Vector2;
    if (s == "Vector3") return FieldKind::Vector3;
    if (s == "Color") return FieldKind::Color;
    if (s == "ColorHDR") return FieldKind::ColorHDR;
    if (s == "AssetRef") return FieldKind::AssetRef;
    if (s == "EntityRef") return FieldKind::EntityRef;
    if (s == "ReadOnlyText") return FieldKind::ReadOnlyText;
    return FieldKind::String;
}

const char* FieldKindToString(FieldKind k) noexcept {
    switch (k) {
        case FieldKind::Bool: return "Bool";
        case FieldKind::Int: return "Int";
        case FieldKind::Float: return "Float";
        case FieldKind::String: return "String";
        case FieldKind::Enum: return "Enum";
        case FieldKind::Vector2: return "Vector2";
        case FieldKind::Vector3: return "Vector3";
        case FieldKind::Color: return "Color";
        case FieldKind::ColorHDR: return "ColorHDR";
        case FieldKind::AssetRef: return "AssetRef";
        case FieldKind::EntityRef: return "EntityRef";
        case FieldKind::ReadOnlyText: return "ReadOnlyText";
    }
    return "String";
}

class SchemaPropertyCommand final : public IEditorCommand {
public:
    SchemaPropertyCommand(
        SchemaDocumentModel& doc,
        std::vector<std::uint64_t> nodeIds,
        std::string cardId,
        std::string propPath,
        std::string nextVal,
        std::string mergeKey)
        : doc_(doc),
          nodeIds_(std::move(nodeIds)),
          cardId_(std::move(cardId)),
          propPath_(std::move(propPath)),
          nextVal_(std::move(nextVal)),
          mergeKey_(std::move(mergeKey)) {}

    bool Execute() override {
        if (!capturedOld_) {
            oldVals_.reserve(nodeIds_.size());
            for (const auto id : nodeIds_) {
                oldVals_.emplace_back(id, doc_.GetPropertyValue(id, cardId_, propPath_));
            }
            capturedOld_ = true;
        }
        bool any = false;
        for (const auto id : nodeIds_) {
            if (doc_.SetPropertyDirectWithoutUndo(id, cardId_, propPath_, nextVal_)) {
                any = true;
            }
        }
        return any;
    }

    void Undo() override {
        for (const auto& [id, prev] : oldVals_) {
            (void)doc_.SetPropertyDirectWithoutUndo(id, cardId_, propPath_, prev);
        }
    }

    [[nodiscard]] std::string Description() const override {
        return "Edit " + cardId_ + "/" + propPath_;
    }

    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }

    bool TryMergeWith(const IEditorCommand& newerCmd) override {
        if (mergeKey_.empty() || newerCmd.MergeKey() != mergeKey_) return false;
        const auto* other = dynamic_cast<const SchemaPropertyCommand*>(&newerCmd);
        if (!other || other->nodeIds_ != nodeIds_ || other->cardId_ != cardId_ || other->propPath_ != propPath_) {
            return false;
        }
        nextVal_ = other->nextVal_;
        return true;
    }

private:
    SchemaDocumentModel& doc_;
    std::vector<std::uint64_t> nodeIds_;
    std::string cardId_;
    std::string propPath_;
    std::string nextVal_;
    std::string mergeKey_;
    bool capturedOld_ = false;
    std::vector<std::pair<std::uint64_t, std::string>> oldVals_;
};

class SchemaSnapshotCommand final : public IEditorCommand {
public:
    SchemaSnapshotCommand(
        SchemaDocumentModel& doc,
        std::vector<SchemaDocumentModel::NodeRecord> beforeNodes,
        std::vector<SchemaDocumentModel::NodeRecord> afterNodes,
        std::string desc)
        : doc_(doc),
          before_(std::move(beforeNodes)),
          after_(std::move(afterNodes)),
          desc_(std::move(desc)) {}

    bool Execute() override {
        doc_.ReplaceAllNodes(after_);
        return true;
    }

    void Undo() override {
        doc_.ReplaceAllNodes(before_);
    }

    [[nodiscard]] std::string Description() const override { return desc_; }

private:
    SchemaDocumentModel& doc_;
    std::vector<SchemaDocumentModel::NodeRecord> before_;
    std::vector<SchemaDocumentModel::NodeRecord> after_;
    std::string desc_;
};

} // namespace

ComponentSchemaRegistry::ComponentSchemaRegistry() {
    RegisterDefaults();
}

void ComponentSchemaRegistry::Clear() {
    byTypeId_.clear();
    order_.clear();
}

void ComponentSchemaRegistry::RegisterDefaults() {
    Clear();

    // Default workbench ViewModel / Sample Data & Spatial Transform schemas
    ComponentTypeSchema vm{};
    vm.typeId = "ViewModelSampleData";
    vm.displayName = "ViewModel Sample Data";
    vm.category = "UI DataContext";
    vm.iconKey = "dataclass";
    vm.removable = false;
    vm.fields = {
        {"Title", "Title", FieldKind::String, "AeroStudio HUD", "AeroStudio HUD"},
        {"Subtitle", "Subtitle", FieldKind::String, "Hardware Accelerated UI", "Hardware Accelerated UI"},
        {"AccentColor", "Accent Color", FieldKind::Color, "#FF38BDF8", "#FF38BDF8"},
        {"Progress", "Progress", FieldKind::Float, "0.75", "0.75", 0.0, 1.0, 0.01},
        {"IsInteractive", "Interactive", FieldKind::Bool, "true", "true"},
    };
    RegisterSchema(std::move(vm));

    ComponentTypeSchema tr{};
    tr.typeId = "Transform";
    tr.displayName = "Transform";
    tr.category = "Spatial";
    tr.iconKey = "transform";
    tr.removable = false;
    tr.actions = {{"ResetTransform", "Reset Transform"}};
    tr.fields = {
        {"Position", "Position", FieldKind::Vector3, "0,0,0", "0,0,0", -1e6, 1e6, 0.1, "m"},
        {"Rotation", "Rotation", FieldKind::Vector3, "0,0,0", "0,0,0", -360.0, 360.0, 1.0, "deg"},
        {"Scale", "Scale", FieldKind::Vector3, "1,1,1", "1,1,1", 0.001, 1e4, 0.05},
    };
    RegisterSchema(std::move(tr));

    ComponentTypeSchema uiHost{};
    uiHost.typeId = "UiDocumentMount";
    uiHost.displayName = "UI Document Mount";
    uiHost.category = "UI";
    uiHost.iconKey = "xaml";
    uiHost.removable = true;
    uiHost.fields = {
        {"XamlPath", "XAML View", FieldKind::AssetRef, "ui/MainHud.xaml", "ui/MainHud.xaml", 0, 0, 0, {}, {}, {}, ".xaml"},
        {"ControllerClass", "Script Class", FieldKind::String, "", ""},
    };
    RegisterSchema(std::move(uiHost));
}

void ComponentSchemaRegistry::RegisterSchema(ComponentTypeSchema schema) {
    if (schema.typeId.empty()) return;
    if (byTypeId_.find(schema.typeId) == byTypeId_.end()) {
        order_.push_back(schema.typeId);
    }
    byTypeId_[schema.typeId] = std::move(schema);
}

std::size_t ComponentSchemaRegistry::RegisterSchemasFromJson(std::string_view jsonText, std::string* outError) {
    std::string err;
    const auto parsed = realscript::tooling::Json::parse(std::string(jsonText), err);
    if (!parsed.has_value()) {
        if (outError) *outError = err;
        return 0u;
    }

    auto parseOne = [&](const realscript::tooling::Json& item) -> bool {
        if (!item.isObject()) return false;
        ComponentTypeSchema sc{};
        if (const auto* v = item.find("typeId"); v && v->isString()) sc.typeId = v->stringValue();
        if (sc.typeId.empty()) return false;
        if (const auto* v = item.find("displayName"); v && v->isString()) sc.displayName = v->stringValue();
        else sc.displayName = sc.typeId;
        if (const auto* v = item.find("category"); v && v->isString()) sc.category = v->stringValue();
        if (const auto* v = item.find("icon"); v && v->isString()) sc.iconKey = v->stringValue();
        if (const auto* v = item.find("removable"); v && v->isBool()) sc.removable = v->boolValue();

        if (const auto* acts = item.find("actions"); acts && acts->isArray()) {
            for (const auto& a : acts->arrayValue()) {
                if (!a.isObject()) continue;
                CardActionSchema act{};
                if (const auto* id = a.find("id"); id && id->isString()) act.id = id->stringValue();
                if (const auto* lb = a.find("label"); lb && lb->isString()) act.label = lb->stringValue();
                if (!act.id.empty()) sc.actions.push_back(std::move(act));
            }
        }
        if (const auto* flds = item.find("fields"); flds && flds->isArray()) {
            for (const auto& f : flds->arrayValue()) {
                if (!f.isObject()) continue;
                PropertyFieldSchema fs{};
                if (const auto* v = f.find("path"); v && v->isString()) fs.path = v->stringValue();
                if (fs.path.empty()) continue;
                if (const auto* v = f.find("label"); v && v->isString()) fs.label = v->stringValue();
                else fs.label = fs.path;
                if (const auto* v = f.find("kind"); v && v->isString()) fs.kind = ParseFieldKind(v->stringValue());
                if (const auto* v = f.find("default"); v && v->isString()) {
                    fs.defaultValue = v->stringValue();
                    fs.currentValue = fs.defaultValue;
                }
                if (const auto* v = f.find("min"); v && v->isNumber()) fs.minVal = v->numberValue();
                if (const auto* v = f.find("max"); v && v->isNumber()) fs.maxVal = v->numberValue();
                if (const auto* v = f.find("step"); v && v->isNumber()) fs.step = v->numberValue();
                if (const auto* v = f.find("unit"); v && v->isString()) fs.unit = v->stringValue();
                if (const auto* v = f.find("visibleWhen"); v && v->isString()) fs.visibleWhen = v->stringValue();
                if (const auto* v = f.find("filterExt"); v && v->isString()) fs.assetFilterExt = v->stringValue();
                if (const auto* opts = f.find("options"); opts && opts->isArray()) {
                    for (const auto& o : opts->arrayValue()) {
                        if (o.isString()) fs.enumOptions.push_back(o.stringValue());
                    }
                } else if (const auto* eOpts = f.find("enumOptions"); eOpts && eOpts->isArray()) {
                    for (const auto& o : eOpts->arrayValue()) {
                        if (o.isString()) fs.enumOptions.push_back(o.stringValue());
                    }
                }
                sc.fields.push_back(std::move(fs));
            }
        }
        RegisterSchema(std::move(sc));
        return true;
    };

    std::size_t count = 0u;
    if (parsed->isArray()) {
        for (const auto& el : parsed->arrayValue()) {
            if (parseOne(el)) ++count;
        }
    } else if (parsed->isObject()) {
        if (const auto* arr = parsed->find("schemas"); arr && arr->isArray()) {
            for (const auto& el : arr->arrayValue()) {
                if (parseOne(el)) ++count;
            }
        } else if (parseOne(*parsed)) {
            ++count;
        }
    }
    return count;
}

const ComponentTypeSchema* ComponentSchemaRegistry::FindSchema(std::string_view typeId) const noexcept {
    const auto it = byTypeId_.find(std::string(typeId));
    return it != byTypeId_.end() ? &it->second : nullptr;
}

std::vector<ComponentTypeSchema> ComponentSchemaRegistry::AllSchemas() const {
    std::vector<ComponentTypeSchema> out;
    out.reserve(order_.size());
    for (const auto& k : order_) {
        const auto it = byTypeId_.find(k);
        if (it != byTypeId_.end()) out.push_back(it->second);
    }
    return out;
}

std::string ComponentSchemaRegistry::ExportToJson() const {
    using realscript::tooling::Json;
    Json::Array arr;
    for (const auto& sc : AllSchemas()) {
        Json::Array fieldsArr;
        for (const auto& f : sc.fields) {
            Json::Object fo{
                {"path", f.path},
                {"label", f.label},
                {"kind", FieldKindToString(f.kind)},
                {"default", f.defaultValue},
            };
            fieldsArr.emplace_back(std::move(fo));
        }
        arr.emplace_back(Json::Object{
            {"typeId", sc.typeId},
            {"displayName", sc.displayName},
            {"category", sc.category},
            {"icon", sc.iconKey},
            {"removable", sc.removable},
            {"fields", Json(std::move(fieldsArr))},
        });
    }
    return Json(std::move(arr)).dump();
}

bool ComponentSchemaRegistry::EvaluateVisibleWhen(
    std::string_view conditionExpr,
    const std::map<std::string, std::string>& cardValues) {
    if (conditionExpr.empty()) return true;
    const auto eqPos = conditionExpr.find("==");
    if (eqPos != std::string_view::npos) {
        const std::string key(conditionExpr.substr(0, eqPos));
        const std::string expected(conditionExpr.substr(eqPos + 2u));
        const auto it = cardValues.find(key);
        return it != cardValues.end() && it->second == expected;
    }
    const auto neqPos = conditionExpr.find("!=");
    if (neqPos != std::string_view::npos) {
        const std::string key(conditionExpr.substr(0, neqPos));
        const std::string expected(conditionExpr.substr(neqPos + 2u));
        const auto it = cardValues.find(key);
        return it == cardValues.end() || it->second != expected;
    }
    return true;
}

SchemaDocumentModel::SchemaDocumentModel(EditorTransactionBus& txBus, ComponentSchemaRegistry& registry)
    : txBus_(txBus), registry_(registry) {
    NodeRecord root{};
    root.meta.nodeId = nextNodeId_++;
    root.meta.name = "UiRootStage";
    root.meta.primaryType = "ViewModel";
    root.cardOrder = {"Transform", "ViewModelSampleData"};
    for (const auto& cid : root.cardOrder) {
        if (const auto* sc = registry_.FindSchema(cid)) {
            for (const auto& f : sc->fields) {
                root.cardProps[cid][f.path] = f.defaultValue;
            }
        }
    }
    nodes_.push_back(std::move(root));
}

SchemaDocumentModel::NodeRecord* SchemaDocumentModel::FindMutable(std::uint64_t nodeId) noexcept {
    for (auto& n : nodes_) {
        if (n.meta.nodeId == nodeId) return &n;
    }
    return nullptr;
}

const SchemaDocumentModel::NodeRecord* SchemaDocumentModel::FindConst(std::uint64_t nodeId) const noexcept {
    for (const auto& n : nodes_) {
        if (n.meta.nodeId == nodeId) return &n;
    }
    return nullptr;
}

bool SchemaDocumentModel::NodeExists(std::uint64_t nodeId) const noexcept {
    return FindConst(nodeId) != nullptr;
}

const SchemaTreeNode* SchemaDocumentModel::FindTreeNode(std::uint64_t nodeId) const noexcept {
    const auto* n = FindConst(nodeId);
    return n ? &n->meta : nullptr;
}

std::uint64_t SchemaDocumentModel::FindNodeByName(std::string_view name) const noexcept {
    for (const auto& n : nodes_) {
        if (n.meta.name == name || (!n.meta.uniqueName.empty() && n.meta.uniqueName == name)) {
            return n.meta.nodeId;
        }
    }
    return 0u;
}

void SchemaDocumentModel::EnumerateTreeNodes(std::vector<SchemaTreeNode>& outNodes) const {
    outNodes.clear();
    outNodes.reserve(nodes_.size());
    for (const auto& n : nodes_) {
        SchemaTreeNode copy = n.meta;
        copy.attachedCardIds = n.cardOrder;
        outNodes.push_back(std::move(copy));
    }
}

bool SchemaDocumentModel::GetNodePropertySchema(
    std::uint64_t nodeId,
    std::vector<PropertyCardSchema>& outCards) const {
    outCards.clear();
    const auto* rec = FindConst(nodeId);
    if (!rec) return false;

    for (const auto& cardId : rec->cardOrder) {
        PropertyCardSchema card{};
        card.cardId = cardId;
        const auto cardIt = rec->cardProps.find(cardId);
        const std::map<std::string, std::string> emptyMap;
        const auto& valMap = (cardIt != rec->cardProps.end()) ? cardIt->second : emptyMap;

        if (const auto* schema = registry_.FindSchema(cardId)) {
            card.title = schema->displayName;
            card.category = schema->category;
            card.iconKey = schema->iconKey;
            card.removable = schema->removable;
            card.actions = schema->actions;
            for (const auto& f : schema->fields) {
                if (!ComponentSchemaRegistry::EvaluateVisibleWhen(f.visibleWhen, valMap)) {
                    continue;
                }
                PropertyFieldSchema inst = f;
                if (const auto vit = valMap.find(f.path); vit != valMap.end()) {
                    inst.currentValue = vit->second;
                } else {
                    inst.currentValue = f.defaultValue;
                }
                inst.isPrefabOverride =
                    rec->prefabOverriddenKeys.find(cardId + "/" + f.path) != rec->prefabOverriddenKeys.end();
                card.fields.push_back(std::move(inst));
            }
        } else {
            card.title = cardId;
            card.category = "Custom";
            card.removable = true;
            for (const auto& [k, v] : valMap) {
                PropertyFieldSchema fs{};
                fs.path = k;
                fs.label = k;
                fs.kind = FieldKind::String;
                fs.currentValue = v;
                fs.isPrefabOverride =
                    rec->prefabOverriddenKeys.find(cardId + "/" + k) != rec->prefabOverriddenKeys.end();
                card.fields.push_back(std::move(fs));
            }
        }
        outCards.push_back(std::move(card));
    }
    return true;
}

bool SchemaDocumentModel::GetMultiNodePropertySchema(
    const std::vector<std::uint64_t>& nodeIds,
    std::vector<PropertyCardSchema>& outCards) const {
    outCards.clear();
    if (nodeIds.empty()) return false;
    if (nodeIds.size() == 1u) {
        return GetNodePropertySchema(nodeIds.front(), outCards);
    }
    if (!GetNodePropertySchema(nodeIds.front(), outCards)) {
        return false;
    }

    // Intersect common cards & compute Mixed ("—") status across selected nodes
    std::vector<PropertyCardSchema> common;
    for (auto& card : outCards) {
        bool sharedByAll = true;
        for (std::size_t i = 1u; i < nodeIds.size(); ++i) {
            const auto* other = FindConst(nodeIds[i]);
            if (!other || std::find(other->cardOrder.begin(), other->cardOrder.end(), card.cardId) == other->cardOrder.end()) {
                sharedByAll = false;
                break;
            }
        }
        if (!sharedByAll) continue;

        for (auto& f : card.fields) {
            for (std::size_t i = 1u; i < nodeIds.size(); ++i) {
                const std::string otherVal = GetPropertyValue(nodeIds[i], card.cardId, f.path);
                if (otherVal != f.currentValue) {
                    f.isMixed = true;
                    break;
                }
            }
        }
        common.push_back(std::move(card));
    }
    outCards = std::move(common);
    return true;
}

std::string SchemaDocumentModel::GetPropertyValue(
    std::uint64_t nodeId,
    std::string_view cardId,
    std::string_view propPath) const {
    const auto* rec = FindConst(nodeId);
    if (!rec) return {};
    const auto cit = rec->cardProps.find(std::string(cardId));
    if (cit != rec->cardProps.end()) {
        const auto pit = cit->second.find(std::string(propPath));
        if (pit != cit->second.end()) return pit->second;
    }
    if (const auto* sc = registry_.FindSchema(cardId)) {
        for (const auto& f : sc->fields) {
            if (f.path == propPath) return f.defaultValue;
        }
    }
    return {};
}

bool SchemaDocumentModel::SetPropertyDirectWithoutUndo(
    std::uint64_t nodeId,
    std::string_view cardId,
    std::string_view propPath,
    std::string_view value) {
    auto* rec = FindMutable(nodeId);
    if (!rec) return false;
    const std::string cKey(cardId);
    const std::string pKey(propPath);
    if (std::find(rec->cardOrder.begin(), rec->cardOrder.end(), cKey) == rec->cardOrder.end()) {
        rec->cardOrder.push_back(cKey);
    }
    rec->cardProps[cKey][pKey] = std::string(value);
    if (rec->meta.isPrefabInstance) {
        rec->prefabOverriddenKeys.insert(cKey + "/" + pKey);
    }
    if (livePatchHook_) {
        livePatchHook_(nodeId, cKey + "/" + pKey, value);
    }
    return true;
}

bool SchemaDocumentModel::ApplyPropertyMutation(
    std::uint64_t nodeId,
    std::string_view cardId,
    std::string_view propPath,
    std::string_view value,
    std::string_view mergeKey) {
    return ApplyMultiPropertyMutation({nodeId}, cardId, propPath, value, mergeKey);
}

bool SchemaDocumentModel::ApplyMultiPropertyMutation(
    const std::vector<std::uint64_t>& nodeIds,
    std::string_view cardId,
    std::string_view propPath,
    std::string_view value,
    std::string_view mergeKey) {
    if (nodeIds.empty()) return false;
    return txBus_.Commit(std::make_unique<SchemaPropertyCommand>(
        *this,
        nodeIds,
        std::string(cardId),
        std::string(propPath),
        std::string(value),
        std::string(mergeKey)));
}

bool SchemaDocumentModel::ExecuteCardAction(
    std::uint64_t nodeId,
    std::string_view cardId,
    std::string_view actionId) {
    if (cardId == "Transform" && actionId == "ResetTransform") {
        std::vector<std::unique_ptr<IEditorCommand>> cmds;
        cmds.push_back(std::make_unique<SchemaPropertyCommand>(*this, std::vector<std::uint64_t>{nodeId}, "Transform", "Position", "0,0,0", ""));
        cmds.push_back(std::make_unique<SchemaPropertyCommand>(*this, std::vector<std::uint64_t>{nodeId}, "Transform", "Rotation", "0,0,0", ""));
        cmds.push_back(std::make_unique<SchemaPropertyCommand>(*this, std::vector<std::uint64_t>{nodeId}, "Transform", "Scale", "1,1,1", ""));
        return txBus_.Commit(std::make_unique<BatchCompositeCommand>("Reset Transform", std::move(cmds)));
    }
    return false;
}

void SchemaDocumentModel::ReplaceAllNodes(std::vector<NodeRecord> nextNodes) {
    nodes_ = std::move(nextNodes);
    for (const auto& n : nodes_) {
        if (n.meta.nodeId >= nextNodeId_) {
            nextNodeId_ = n.meta.nodeId + 1u;
        }
    }
}

std::uint64_t SchemaDocumentModel::CreateNode(std::string_view name, std::uint64_t parentId) {
    if (parentId != 0u && !NodeExists(parentId)) return 0u;
    auto before = nodes_;
    auto after = nodes_;
    NodeRecord nr{};
    nr.meta.nodeId = nextNodeId_++;
    nr.meta.parentId = parentId;
    nr.meta.name = name.empty() ? "Node" : std::string(name);
    nr.cardOrder = {"Transform"};
    nr.cardProps["Transform"]["Position"] = "0,0,0";
    nr.cardProps["Transform"]["Rotation"] = "0,0,0";
    nr.cardProps["Transform"]["Scale"] = "1,1,1";
    const std::uint64_t createdId = nr.meta.nodeId;
    after.push_back(std::move(nr));
    if (!txBus_.Commit(std::make_unique<SchemaSnapshotCommand>(
            *this, std::move(before), std::move(after), "Create Node " + std::string(name)))) {
        return 0u;
    }
    return createdId;
}

bool SchemaDocumentModel::DeleteNode(std::uint64_t nodeId) {
    if (!NodeExists(nodeId)) return false;
    auto before = nodes_;
    std::set<std::uint64_t> toDelete{nodeId};
    bool grew = true;
    while (grew) {
        grew = false;
        for (const auto& n : nodes_) {
            if (toDelete.count(n.meta.parentId) > 0 && toDelete.insert(n.meta.nodeId).second) {
                grew = true;
            }
        }
    }
    std::vector<NodeRecord> after;
    for (const auto& n : nodes_) {
        if (toDelete.count(n.meta.nodeId) == 0) after.push_back(n);
    }
    return txBus_.Commit(std::make_unique<SchemaSnapshotCommand>(*this, std::move(before), std::move(after), "Delete Node"));
}

bool SchemaDocumentModel::IsAncestor(std::uint64_t ancestorId, std::uint64_t childId) const noexcept {
    std::uint64_t cur = childId;
    int guard = 0;
    while (cur != 0u && guard++ < 1024) {
        if (cur == ancestorId) return true;
        const auto* rec = FindConst(cur);
        cur = rec ? rec->meta.parentId : 0u;
    }
    return false;
}

bool SchemaDocumentModel::ReparentNode(std::uint64_t nodeId, std::uint64_t newParentId) {
    if (nodeId == 0u || nodeId == newParentId) return false;
    if (newParentId != 0u && (!NodeExists(newParentId) || IsAncestor(nodeId, newParentId))) return false;
    const auto* cur = FindConst(nodeId);
    if (!cur) return false;
    auto before = nodes_;
    auto after = nodes_;
    for (auto& n : after) {
        if (n.meta.nodeId == nodeId) n.meta.parentId = newParentId;
    }
    return txBus_.Commit(std::make_unique<SchemaSnapshotCommand>(*this, std::move(before), std::move(after), "Reparent Node"));
}

bool SchemaDocumentModel::AddComponentCard(std::uint64_t nodeId, std::string_view typeId) {
    const auto* cur = FindConst(nodeId);
    if (!cur || typeId.empty()) return false;
    const std::string key(typeId);
    if (std::find(cur->cardOrder.begin(), cur->cardOrder.end(), key) != cur->cardOrder.end()) return false;
    auto before = nodes_;
    auto after = nodes_;
    for (auto& n : after) {
        if (n.meta.nodeId == nodeId) {
            n.cardOrder.push_back(key);
            if (const auto* sc = registry_.FindSchema(key)) {
                for (const auto& f : sc->fields) {
                    n.cardProps[key][f.path] = f.defaultValue;
                }
            }
        }
    }
    return txBus_.Commit(std::make_unique<SchemaSnapshotCommand>(*this, std::move(before), std::move(after), "Add " + key));
}

bool SchemaDocumentModel::RemoveComponentCard(std::uint64_t nodeId, std::string_view typeId) {
    const auto* cur = FindConst(nodeId);
    if (!cur || typeId.empty()) return false;
    if (const auto* sc = registry_.FindSchema(typeId); sc && !sc->removable) return false;
    const std::string key(typeId);
    if (std::find(cur->cardOrder.begin(), cur->cardOrder.end(), key) == cur->cardOrder.end()) return false;
    auto before = nodes_;
    auto after = nodes_;
    for (auto& n : after) {
        if (n.meta.nodeId == nodeId) {
            n.cardOrder.erase(std::remove(n.cardOrder.begin(), n.cardOrder.end(), key), n.cardOrder.end());
            n.cardProps.erase(key);
        }
    }
    return txBus_.Commit(std::make_unique<SchemaSnapshotCommand>(*this, std::move(before), std::move(after), "Remove " + key));
}

bool SchemaDocumentModel::SetNodeName(std::uint64_t nodeId, std::string_view newName) {
    if (newName.empty() || !NodeExists(nodeId)) return false;
    auto before = nodes_;
    auto after = nodes_;
    for (auto& n : after) {
        if (n.meta.nodeId == nodeId) n.meta.name = std::string(newName);
    }
    return txBus_.Commit(std::make_unique<SchemaSnapshotCommand>(*this, std::move(before), std::move(after), "Rename Node"));
}

bool SchemaDocumentModel::SetNodeActive(std::uint64_t nodeId, bool active) {
    if (!NodeExists(nodeId)) return false;
    auto before = nodes_;
    auto after = nodes_;
    for (auto& n : after) {
        if (n.meta.nodeId == nodeId) n.meta.active = active;
    }
    return txBus_.Commit(std::make_unique<SchemaSnapshotCommand>(*this, std::move(before), std::move(after), "Toggle Node Active"));
}

bool SchemaDocumentModel::SetNodeLocked(std::uint64_t nodeId, bool locked) {
    if (!NodeExists(nodeId)) return false;
    auto before = nodes_;
    auto after = nodes_;
    for (auto& n : after) {
        if (n.meta.nodeId == nodeId) n.meta.locked = locked;
    }
    return txBus_.Commit(std::make_unique<SchemaSnapshotCommand>(*this, std::move(before), std::move(after), "Toggle Node Lock"));
}

bool SchemaDocumentModel::RewriteAssetPaths(std::string_view oldRelPath, std::string_view newRelPath) {
    const std::string normOld = realscript::text::AssetGuid::normalizeAssetPath(oldRelPath);
    const std::string normNew = realscript::text::AssetGuid::normalizeAssetPath(newRelPath);
    if (normOld.empty() || normNew.empty() || normOld == normNew) return false;
    bool changed = false;
    for (auto& n : nodes_) {
        if (!n.meta.prefabPath.empty() && realscript::text::AssetGuid::normalizeAssetPath(n.meta.prefabPath) == normOld) {
            n.meta.prefabPath = normNew;
            changed = true;
        }
        for (auto& [cid, fmap] : n.cardProps) {
            (void)cid;
            for (auto& [fk, fv] : fmap) {
                (void)fk;
                if (!fv.empty() && realscript::text::AssetGuid::normalizeAssetPath(fv) == normOld) {
                    fv = normNew;
                    changed = true;
                }
            }
        }
    }
    return changed;
}

std::string SchemaDocumentModel::SerializeToText() const {
    std::ostringstream out;
    out << "@aero-scene guid=" << guid_.toString() << " version=2 name=\"" << docName_ << "\"\n\n";
    for (const auto& n : nodes_) {
        out << "[entity id=" << n.meta.nodeId << "]\n"
            << "name=\"" << n.meta.name << "\"\n"
            << "parent=" << n.meta.parentId << "\n"
            << "active=" << (n.meta.active ? "true" : "false") << "\n"
            << "locked=" << (n.meta.locked ? "true" : "false") << "\n";
        if (n.meta.isPrefabInstance) {
            out << "prefab.path=\"" << n.meta.prefabPath << "\"\n";
        }
        for (const auto& cid : n.cardOrder) {
            out << "card.add=\"" << cid << "\"\n";
            if (const auto cit = n.cardProps.find(cid); cit != n.cardProps.end()) {
                for (const auto& [pk, pv] : cit->second) {
                    out << "prop." << cid << "." << pk << "=\"" << pv << "\"\n";
                }
            }
        }
        for (const auto& ov : n.prefabOverriddenKeys) {
            out << "override.key=\"" << ov << "\"\n";
        }
        out << "\n";
    }
    return out.str();
}

bool SchemaDocumentModel::ParseFromText(std::string_view text, std::string* outError) {
    if (text.empty()) {
        if (outError) *outError = "Empty schema/scene document";
        return false;
    }

    std::vector<NodeRecord> parsedNodes;
    NodeRecord* cur = nullptr;
    std::uint64_t maxId = 0u;

    auto unquote = [](std::string_view s) -> std::string {
        while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
        if (s.size() >= 2u && s.front() == '"' && s.back() == '"') {
            return std::string(s.substr(1u, s.size() - 2u));
        }
        return std::string(s);
    };

    std::istringstream iss{std::string(text)};
    std::string line;
    bool sawHeaderOrEntity = false;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;

        if (line.rfind("@aero-scene", 0) == 0 || line.rfind("@aero-schema", 0) == 0) {
            sawHeaderOrEntity = true;
            if (const auto gp = line.find("guid="); gp != std::string::npos && gp + 41u <= line.size()) {
                if (const auto g = realscript::text::AssetGuid::parse(std::string_view(line).substr(gp + 5u, 36u))) {
                    guid_ = *g;
                }
            }
            if (const auto np = line.find("name=\""); np != std::string::npos) {
                const auto e = line.find('"', np + 6u);
                if (e != std::string::npos) docName_ = line.substr(np + 6u, e - (np + 6u));
            }
            continue;
        }

        if (line.front() == '[' && line.rfind("[entity", 0) == 0) {
            sawHeaderOrEntity = true;
            NodeRecord nr{};
            nr.cardOrder = {"Transform"};
            nr.cardProps["Transform"]["Position"] = "0,0,0";
            nr.cardProps["Transform"]["Rotation"] = "0,0,0";
            nr.cardProps["Transform"]["Scale"] = "1,1,1";
            if (const auto ip = line.find("id="); ip != std::string::npos) {
                nr.meta.nodeId = std::strtoull(line.c_str() + ip + 3u, nullptr, 10);
            }
            if (nr.meta.nodeId == 0u) nr.meta.nodeId = ++maxId;
            maxId = std::max(maxId, nr.meta.nodeId);
            if (const auto pp = line.find("parent="); pp != std::string::npos) {
                nr.meta.parentId = std::strtoull(line.c_str() + pp + 7u, nullptr, 10);
            }
            if (const auto np = line.find("name=\""); np != std::string::npos) {
                const auto e = line.find('"', np + 6u);
                if (e != std::string::npos) nr.meta.name = line.substr(np + 6u, e - (np + 6u));
            }
            parsedNodes.push_back(std::move(nr));
            cur = &parsedNodes.back();
            continue;
        }

        if (!cur) continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string_view key = std::string_view(line).substr(0, eq);
        const std::string val = unquote(std::string_view(line).substr(eq + 1u));

        auto ensureCard = [&](const std::string& cid) {
            if (std::find(cur->cardOrder.begin(), cur->cardOrder.end(), cid) == cur->cardOrder.end()) {
                cur->cardOrder.push_back(cid);
            }
        };

        if (key == "name") cur->meta.name = val;
        else if (key == "unique_name") cur->meta.uniqueName = val;
        else if (key == "parent") cur->meta.parentId = std::strtoull(val.c_str(), nullptr, 10);
        else if (key == "active") cur->meta.active = (val == "true" || val == "1");
        else if (key == "locked") cur->meta.locked = (val == "true" || val == "1");
        else if (key == "pos" || key == "transform.pos") cur->cardProps["Transform"]["Position"] = val;
        else if (key == "rot" || key == "transform.rot") cur->cardProps["Transform"]["Rotation"] = val;
        else if (key == "scale" || key == "transform.scale") cur->cardProps["Transform"]["Scale"] = val;
        else if (key == "prefab.path") {
            cur->meta.isPrefabInstance = !val.empty();
            cur->meta.prefabPath = val;
        } else if (key == "card.add") {
            ensureCard(val);
        } else if (key == "override.key") {
            cur->prefabOverriddenKeys.insert(val);
        } else if (key.rfind("prop.", 0) == 0) {
            const auto rest = key.substr(5u);
            const auto dot = rest.find('.');
            if (dot != std::string_view::npos) {
                const std::string cid(rest.substr(0, dot));
                const std::string pk(rest.substr(dot + 1u));
                ensureCard(cid);
                cur->cardProps[cid][pk] = val;
            }
        } else if (key.rfind("mesh3d.", 0) == 0) {
            ensureCard("MeshRenderer3D");
            cur->cardProps["MeshRenderer3D"][std::string(key.substr(7u))] = val;
        } else if (key.rfind("camera.", 0) == 0) {
            ensureCard("CameraComponent");
            cur->cardProps["CameraComponent"][std::string(key.substr(7u))] = val;
        } else if (key.rfind("light3d.", 0) == 0) {
            ensureCard("DirectionalLight3D");
            cur->cardProps["DirectionalLight3D"][std::string(key.substr(8u))] = val;
        } else if (key.rfind("sprite2d.", 0) == 0) {
            ensureCard("SpriteRenderer2D");
            cur->cardProps["SpriteRenderer2D"][std::string(key.substr(9u))] = val;
        } else if (key == "script.begin") {
            const auto comma = val.find(',');
            const std::string scType = unquote(comma != std::string::npos ? std::string_view(val).substr(0, comma) : std::string_view(val));
            if (!scType.empty()) ensureCard(scType);
        }
    }

    if (!sawHeaderOrEntity) {
        if (outError) *outError = "Unrecognized schema/scene document header";
        return false;
    }

    nodes_ = std::move(parsedNodes);
    nextNodeId_ = maxId + 1u;
    return true;
}

bool SchemaDocumentModel::LoadFromFile(const std::filesystem::path& path, std::string* outError) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        if (outError) *outError = "Failed to open schema document: " + path.string();
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ParseFromText(ss.str(), outError);
}

bool SchemaDocumentModel::SaveToFile(const std::filesystem::path& path, std::string* outError) const {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        if (outError) *outError = "Failed to write schema document: " + path.string();
        return false;
    }
    const std::string text = SerializeToText();
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return out.good();
}

bool SchemaDocumentModel::SaveShardedDirectory(const std::filesystem::path& dirPath, std::string* outError) const {
    std::error_code ec;
    const auto entsDir = dirPath / "entities";
    std::filesystem::create_directories(entsDir, ec);
    if (!SaveToFile(dirPath / "scene.ascene", outError)) return false;
    for (const auto& n : nodes_) {
        std::ofstream out(entsDir / (std::to_string(n.meta.nodeId) + ".aent"), std::ios::binary);
        if (out.is_open()) {
            out << "[entity id=" << n.meta.nodeId << "]\nname=\"" << n.meta.name << "\"\nparent=" << n.meta.parentId << "\n";
        }
    }
    return true;
}

bool SchemaDocumentModel::LoadShardedDirectory(const std::filesystem::path& dirPath, std::string* outError) {
    return LoadFromFile(dirPath / "scene.ascene", outError);
}

} // namespace aero_studio::bridge
