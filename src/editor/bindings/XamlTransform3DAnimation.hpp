#pragma once

#include "XamlTransform3DAuthoring.hpp"
#include "../editors/XamlNameScope.hpp"
#include "aero_studio/editors/XamlVsmAndStoryboardCodec.hpp"

namespace aero_studio::xaml_3d_animation {

using xaml_transform_3d::Doc;
using xaml_transform_3d::Node;
using xaml_transform_3d::Trim;
using xaml_transform_3d::kFields;

inline constexpr float kTimeLimit = 600.0f;
inline constexpr float kKeyEpsilon = 0.00051f;

inline std::string_view Name(const Doc& doc, const Node& n) {
    return doc.GetAttributeValue(n.id, "x:Name").value_or(doc.GetAttributeValue(n.id, "Name").value_or(""));
}

// Compare real CompositeTransform3D paths across namespace aliases, but never
// conflate PlaneProjection or 2D translates bearing the same leaf name.
inline std::string_view FieldOf(std::string_view path) {
    path = Trim(path);
    if (path.find("Transform3D") == std::string_view::npos ||
        path.find("PlaneProjection") != std::string_view::npos) return {};
    if (!path.empty() && path.back() == ')') path.remove_suffix(1);
    const auto dot = path.rfind('.');
    if (dot == std::string_view::npos) return {};
    const auto leaf = Trim(path.substr(dot + 1u));
    for (const auto field : kFields) if (field == leaf) return field;
    return {};
}

struct Context {
    xaml_transform_3d::Selection transform;
    std::string token, target;
    std::int32_t scope = -1;
};

inline Context Inspect(const XamlDesignerController& designer, std::string_view document) {
    const auto& dom = designer.Dom();
    const auto* owner = dom.GetElement(designer.SelectedElementId());
    if (document.empty() || !owner || !xaml_vfx::Presentation(dom, *owner) ||
        designer.SelectedElementIds().size() != 1u || dom.SourceText() != designer.SourceText()) return {};
    const auto scope = xaml_ops::NameScopeOf(dom, owner->id);
    const auto isolation = designer.IsolatedScopeElementId();
    if (scope < 0 || (scope != dom.RootElementId() &&
        (isolation < 0 || xaml_ops::NameScopeOf(dom, isolation) != scope))) return {};
    for (auto p = owner; p && p->id != scope; p = dom.GetElement(p->parentId)) {
        if (designer.IsElementLocked(p->id) || p->localName == "ResourceDictionary" ||
            p->localName.find('.') != std::string::npos) return {};
    }
    if (designer.IsElementLocked(scope) || designer.IsElementLocked(owner->id)) return {};
    auto transform = xaml_transform_3d::InspectElement(dom, *owner);
    const auto name = Name(dom, *owner);
    if (transform.kind != xaml_transform_3d::Kind::Composite || name.empty()) return {};
    for (const auto& n : dom.Elements())
        if (n.id != owner->id && Name(dom, n) == name && xaml_ops::NameScopeOf(dom, n.id) == scope)
            return {};
    Context out;
    out.scope = scope;
    out.target = name;
    out.transform = std::move(transform);
    out.token = std::to_string(std::hash<std::string_view>{}(document)) + ":" +
        std::to_string(scope) + ":" + std::to_string(owner->id) + ":" +
        std::to_string(std::hash<std::string_view>{}(dom.SourceText()));
    return out;
}

inline bool Numeric(std::string_view text, float lo, float hi, float& number) {
    text = Trim(text);
    if (!text.empty() && text.front() == '+') text.remove_prefix(1);
    if (text.empty()) return false;
    const auto* end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, number, std::chars_format::fixed);
    return parsed.ec == std::errc{} && parsed.ptr == end && std::isfinite(number) && number >= lo && number <= hi;
}

inline bool Fail(std::string& error, std::string_view why) {
    error = why;
    return false;
}

inline std::int32_t FindTarget(const Doc& dom, const Context& ctx) {
    for (const auto& n : dom.Elements())
        if (Name(dom, n) == ctx.target && xaml_ops::NameScopeOf(dom, n.id) == ctx.scope) return n.id;
    return -1;
}

inline std::string NamespaceAlias(Doc& dom, const Node& use) {
    const auto id = use.id;
    auto resolve = [&](std::string_view alias) {
        const std::string q = "xmlns:" + std::string(alias);
        for (auto p = &use; p; p = dom.GetElement(p->parentId))
            if (const auto a = dom.GetAttributeValue(p->id, q)) return *a;
        return std::string_view{};
    };
    for (auto p = &use; p; p = dom.GetElement(p->parentId))
        for (const auto& a : p->attributes)
            if (a.prefix == "xmlns" && a.value == xaml_transform_3d::kExtension &&
                resolve(a.localName) == xaml_transform_3d::kExtension) return a.localName;
    std::string alias = "aero3d";
    for (int i = 1; !resolve(alias).empty(); ++i) alias = "aero3d" + std::to_string(i);
    return dom.SetAttributeInPlace(id, "xmlns:" + alias, xaml_transform_3d::kExtension) ? alias : "";
}

inline bool Edit(Doc& dom, const Context& ctx, std::string_view boardName, std::string_view field,
                 std::string_view value, std::string_view time, std::string_view from,
                 std::string& error) {
    const auto it = std::find(kFields.begin(), kFields.end(), field);
    if (it == kFields.end() || !ctx.transform.fields[static_cast<std::size_t>(it - kFields.begin())].editable)
        return Fail(error, "Choose an editable CompositeTransform3D property.");
    float f = 0.f, t = 0.f, old = 0.f;
    if (!Numeric(value, -xaml_transform_3d::kLimit, xaml_transform_3d::kLimit, f))
        return Fail(error, "Enter a finite 3D value between -100000 and 100000.");
    if (!Numeric(time, 0.f, kTimeLimit, t))
        return Fail(error, "Enter a key time from 0 to 600 seconds.");
    const bool move = !from.empty();
    if (move && !Numeric(from, 0.f, kTimeLimit, old))
        return Fail(error, "Select an authored key to move.");
    auto literal = Trim(value);
    if (literal.front() == '+') literal.remove_prefix(1);
    boardName = Trim(boardName);
    if (boardName.empty() || boardName.find_first_of("{}\r\n\t") != std::string_view::npos)
        return Fail(error, "Open a named storyboard first.");

    std::int32_t boardId = -1;
    for (const auto& n : dom.Elements()) {
        if (n.localName != "Storyboard" || !xaml_vfx::Presentation(dom, n) ||
            xaml_ops::NameScopeOf(dom, n.id) != ctx.scope) continue;
        const auto key = dom.GetAttributeValue(n.id, "x:Key");
        if ((!key || *key != boardName) && Name(dom, n) != boardName) continue;
        const auto* parent = dom.GetElement(n.parentId);
        if (!key || !parent || (parent->localName != "ResourceDictionary" &&
            xaml_transform_3d::LastPart(parent->localName) != "Resources"))
            return Fail(error, "Select a resource Storyboard, not a Visual State or trigger-owned transition.");
        if (boardId >= 0) return Fail(error, "That storyboard is ambiguous in the selected XAML scope.");
        boardId = n.id;
    }
    if (boardId < 0 && (boardName != "Normal_Transition" || move))
        return Fail(error, "The storyboard is not in this XAML scope.");

    const auto boards = XamlVsmAndStoryboardCodec::ParseStoryboardsFromDom(dom);
    const XamlStoryboardTrack* selected = nullptr;
    for (const auto& board : boards) {
        if (board.name != boardName || board.scopeElementId != ctx.scope) continue;
        for (const auto& tr : board.tracks) {
            if (tr.targetName != ctx.target || FieldOf(tr.targetProperty) != field) continue;
            if (selected) return Fail(error, "Multiple 3D tracks target this property.");
            selected = &tr;
        }
    }
    if (selected && selected->valueKind != XamlTrackValueKind::Double)
        return Fail(error, "This authored 3D animation is not a numeric track.");

    if (move) {
        if (!selected) return Fail(error, "Select an authored 3D key to move.");
        auto track = *selected;
        auto& frames = track.keyFrames;
        std::size_t hit = frames.size();
        for (std::size_t i = 0; i < frames.size(); ++i) {
            if (std::fabs(track.beginTimeSec + frames[i].timeSec - old) <= kKeyEpsilon) {
                if (hit != frames.size()) return Fail(error, "Multiple keys match that time.");
                hit = i;
            }
        }
        if (hit == frames.size()) return Fail(error, "The selected key changed; select it again.");
        const float relative = t - track.beginTimeSec;
        if (relative < 0.f || (hit > 0 && relative <= frames[hit - 1u].timeSec + kKeyEpsilon) ||
            (hit + 1u < frames.size() && relative >= frames[hit + 1u].timeSec - kKeyEpsilon))
            return Fail(error, "Move the key between its neighbors and after the track start.");
        frames[hit].timeSec = relative;
        frames[hit].value = literal;
        return XamlVsmAndStoryboardCodec::UpsertStoryboardInDom(dom, boardName, {track}, &error, ctx.scope);
    }

    if (selected)
        return XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
            dom, boardName, ctx.transform.owner, selected->targetProperty, t, literal, kKeyEpsilon, &error);
    const auto* use = dom.GetElement(boardId >= 0 ? boardId : ctx.scope);
    if (!use) return Fail(error, "The storyboard scope changed.");
    const auto alias = NamespaceAlias(dom, *use);
    if (alias.empty()) return Fail(error, "Cannot qualify the 3D target property in this scope.");
    const std::string property = "(" + alias + ":Element.Transform3D).(" + alias +
        ":CompositeTransform3D." + std::string(field) + ")";
    // Hold the authored pose at time zero when creating a delayed first key.
    // Apply as one outer transaction (working DOM only).
    if (t > kKeyEpsilon) {
        const auto& authored = ctx.transform.fields[static_cast<std::size_t>(it - kFields.begin())].value;
        if (!XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(dom, boardName, ctx.transform.owner,
                property, 0.f, authored, kKeyEpsilon, &error)) return false;
    }
    return XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(dom, boardName, FindTarget(dom, ctx),
        property, t, literal, kKeyEpsilon, &error);
}

} // namespace aero_studio::xaml_3d_animation
