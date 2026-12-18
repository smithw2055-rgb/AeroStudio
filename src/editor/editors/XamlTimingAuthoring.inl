// Included into the existing source-preserving storyboard codec.
namespace xaml_timing {

namespace {
bool IsFunction(CurveKind kind) {
    return kind == CurveKind::Quadratic || kind == CurveKind::Cubic || kind == CurveKind::Sine ||
           kind == CurveKind::Back || kind == CurveKind::Bounce || kind == CurveKind::Elastic ||
           kind == CurveKind::Exponential;
}

std::string Prefix(const aero::XamlDomElement& node) {
    return node.prefix.empty() ? "" : node.prefix + ":";
}

std::string AssocName(const StoryDom& dom, std::int32_t id) {
    return std::string(dom.GetAttributeValue(id, "x:Name").value_or(dom.GetAttributeValue(id, "Name").value_or("")));
}

bool InTimingScope(const StoryDom& dom, const aero::XamlDomElement& group, std::int32_t scope) {
    const auto* property = dom.GetElement(group.parentId);
    return TagOf(group) == "VisualStateGroup" && property &&
        TagOf(*property) == "VisualStateManager.VisualStateGroups" &&
        xaml_ops::NameScopeOf(dom, group.id) == scope;
}

std::string TimingGroupName(const StoryDom& dom, std::int32_t group) {
    auto name = AssocName(dom, group);
    return name.empty() ? "CommonStates" : std::move(name);
}

bool IsTransitionPair(const StoryDom& dom, const aero::XamlDomElement& node, const TransitionRef& ref) {
    return TagOf(node) == "VisualTransition" &&
        dom.GetAttributeValue(node.id, "From").value_or("") == ref.from &&
        dom.GetAttributeValue(node.id, "To").value_or("") == ref.to;
}

std::int32_t StoryboardChild(const StoryDom& dom, std::int32_t transition) {
    const auto* node = dom.GetElement(transition);
    if (!node) return -1;
    for (auto id : node->children) {
        const auto* child = dom.GetElement(id);
        if (!child) continue;
        if (TagOf(*child) == "Storyboard") return id;
        if (TagOf(*child) == "VisualTransition.Storyboard") {
            if (child->children.size() == 1u) {
                if (const auto* sb = dom.GetElement(child->children.front()); sb && TagOf(*sb) == "Storyboard")
                    return sb->id;
            }
            return id; // Preserve and reveal uncommon property-element content as source.
        }
    }
    return dom.FindAttribute(transition, "Storyboard") ? transition : -1;
}

bool FindTransition(const StoryDom& dom, const TransitionRef& ref, std::int32_t& container,
                    std::int32_t& group, std::int32_t& transition, std::string* error) {
    if (!dom.GetElement(ref.scope) || ref.group.empty()) return StoryError(error, "Select a VisualStateGroup first.");
    group = container = transition = -1;
    for (const auto& element : dom.Elements()) {
        if ((ref.groupId >= 0 && element.id != ref.groupId) || !InTimingScope(dom, element, ref.scope) ||
            TimingGroupName(dom, element.id) != ref.group) continue;
        if (group >= 0) return StoryError(error, "The VisualStateGroup is ambiguous in this scope.");
        group = element.id;
    }
    if (group < 0) return StoryError(error, "VisualStateGroup is not in the current scope.");
    bool foundFrom = ref.from.empty();
    bool foundTo = ref.to.empty();
    for (const auto id : dom.GetElement(group)->children) {
        const auto* child = dom.GetElement(id);
        if (!child) continue;
        if (TagOf(*child) == "VisualState") {
            const auto name = AssocName(dom, id);
            foundFrom = foundFrom || name == ref.from;
            foundTo = foundTo || name == ref.to;
        }
        if (TagOf(*child) == "VisualStateGroup.Transitions") {
            if (container >= 0) return StoryError(error, "Multiple transitions collections; use XAML source.");
            container = id;
        }
    }
    if (!foundFrom || !foundTo) return StoryError(error, "From/To is not a state of the selected group.");
    if (container >= 0) {
        for (const auto id : dom.GetElement(container)->children) {
            const auto* child = dom.GetElement(id);
            if (!child || !IsTransitionPair(dom, *child, ref)) continue;
            if (transition >= 0) return StoryError(error, "Duplicate transition pair; use XAML source.");
            transition = id;
        }
    }
    if (ref.transitionId >= 0 && transition != ref.transitionId)
        return StoryError(error, "The exact transition row changed. Select it again.");
    return true;
}

struct EaseChild {
    std::int32_t property = -1;
    std::int32_t function = -1;
    Curve curve{CurveKind::Linear};
};

EaseChild ReadEaseChild(const StoryDom& dom, std::int32_t id, std::string_view property) {
    EaseChild result;
    const auto* node = dom.GetElement(id);
    if (!node) return result;
    const std::string qualified = std::string(TagOf(*node)) + "." + std::string(property);
    if (dom.FindAttribute(id, property) || dom.FindAttribute(id, qualified)) {
        result.curve.kind = CurveKind::SourceOnly;
        return result;
    }
    for (const auto ch : node->children) {
        const auto* child = dom.GetElement(ch);
        if (!child || TagOf(*child) != qualified) continue;
        if (result.property >= 0 || child->children.size() != 1u || !child->attributes.empty() ||
            !TrimSv(child->innerText).empty()) {
            result.curve.kind = CurveKind::SourceOnly;
            return result;
        }
        result.property = ch;
        result.function = child->children.front();
    }
    if (result.property < 0) return result;
    const auto* function = dom.GetElement(result.function);
    if (!function || !function->children.empty() || !TrimSv(function->innerText).empty() ||
        std::any_of(function->attributes.begin(), function->attributes.end(),
            [](const auto& attr) { return attr.rawName != "EasingMode"; })) {
        result.curve.kind = CurveKind::SourceOnly;
        return result;
    }
    const auto mode = dom.GetAttributeValue(result.function, "EasingMode").value_or("EaseOut");
    const auto parsed = ParseCurve(TagOf(*function), mode);
    result.curve = parsed && IsFunction(parsed->kind) ? *parsed : Curve{CurveKind::SourceOnly};
    return result;
}

bool RenameElement(StoryDom& dom, std::int32_t id, std::string_view newLocal, std::string* error) {
    const auto* node = dom.GetElement(id);
    if (!node) return StoryError(error, "The source element is no longer available.");
    if (TagOf(*node) == newLocal) return true;
    const auto raw = Prefix(*node) + std::string(newLocal);
    std::vector<aero::XamlTextPatch> patches{{node->openTagSpan.startOffset + 1u, node->rawName.size(), raw}};
    if (!node->isSelfClosing)
        patches.push_back({node->closeTagSpan.startOffset + 2u, node->rawName.size(), raw});
    return StoryDom::Parse(StoryDom::ApplyPatches(dom.SourceText(), std::move(patches)), dom, error);
}

std::string EaseXml(std::string_view prefix, std::string_view owner, std::string_view prop, Curve curve) {
    if (!IsFunction(curve.kind)) return {};
    const auto qualified = std::string(prefix) + std::string(owner) + "." + std::string(prop);
    return "<" + qualified + "><" + std::string(prefix) + CurveName(curve.kind) +
        " EasingMode=\"" + CurveModeName(curve.mode) + "\"/></" + qualified + ">";
}

bool PatchEase(StoryDom& dom, std::int32_t id, std::string_view prop, Curve value, std::string* error) {
    if (value.kind == CurveKind::Keep) return true;
    const auto old = ReadEaseChild(dom, id, prop);
    if (old.curve.kind == CurveKind::SourceOnly)
        return StoryError(error, "This easing is source-only; leave it unchanged or edit XAML.");
    if (value.kind == CurveKind::Linear) {
        if (old.property < 0) return true;
        const auto span = dom.GetElement(old.property)->fullSpan;
        if (std::any_of(dom.Comments().begin(), dom.Comments().end(), [&](const auto& comment) {
                return comment.span.startOffset >= span.startOffset && comment.span.endOffset <= span.endOffset;
            })) return StoryError(error, "The easing includes a source comment; remove it in XAML.");
        // Remove exactly the owned property span. The formatting helper also
        // consumes trailing trivia, which could include another inline child.
        return StoryDom::Parse(StoryDom::ApplyPatches(dom.SourceText(), {{span.startOffset, span.Length(), {}}}), dom, error);
    }
    if (!IsFunction(value.kind)) return StoryError(error, "Unsupported easing type.");
    if (old.property < 0) {
        const auto* owner = dom.GetElement(id);
        return dom.InsertChildInPlace(id, EaseXml(Prefix(*owner), TagOf(*owner), prop, value), 4u, error);
    }
    if (!RenameElement(dom, old.function, CurveName(value.kind), error)) return false;
    return dom.GetAttributeValue(old.function, "EasingMode").value_or("EaseOut") == CurveModeName(value.mode) ||
        dom.SetAttributeInPlace(old.function, "EasingMode", CurveModeName(value.mode), error);
}

bool TimingLiteral(std::string_view text, float& out) {
    if (text.empty() || text.find_first_not_of("0123456789.:") != std::string_view::npos ||
        text.find_first_of("0123456789") == std::string_view::npos) return false;
    if (text.find(':') == std::string_view::npos) return TryParseStrictFloat(text, out) && out >= 0.0f;
    if (std::count(text.begin(), text.end(), ':') != 2) return false;
    out = aero::ParseXamlDurationSeconds(text);
    return std::isfinite(out) && out >= 0.0f;
}

bool FindKey(const StoryDom& dom, const KeyRef& ref, std::int32_t& result, std::string* error) {
    std::int32_t storyboard = -1;
    result = -1;
    if (!dom.GetElement(ref.scope) || ref.storyboard.empty() || (ref.target.empty() && ref.trackId < 0) || ref.property.empty() ||
        !std::isfinite(ref.absoluteSeconds) || ref.absoluteSeconds < 0.0f)
        return StoryError(error, "Select an authored target and keyframe first.");
    if (ref.storyboardId >= 0) {
        const auto* board = dom.GetElement(ref.storyboardId);
        if (!board || TagOf(*board) != "Storyboard" || StoryName(dom, *board) != ref.storyboard ||
            xaml_ops::NameScopeOf(dom, board->id) != ref.scope)
            return StoryError(error, "The selected storyboard source changed.");
        storyboard = board->id;
    } else if (!LocateStoryboard(dom, ref.storyboard, ref.scope, storyboard, error)) return false;
    if (storyboard < 0) return StoryError(error, "No authored storyboard in this scope.");
    bool matchingTrack = false;
    for (const auto id : dom.GetElement(storyboard)->children) {
        const auto* timeline = dom.GetElement(id);
        if (!timeline) continue;
        const auto target = dom.GetAttributeValue(id, "Storyboard.TargetName").value_or(dom.GetAttributeValue(id, "TargetName").value_or(""));
        const auto prop = dom.GetAttributeValue(id, "Storyboard.TargetProperty").value_or(dom.GetAttributeValue(id, "TargetProperty").value_or(""));
        if ((ref.trackId >= 0 && id != ref.trackId) || target != ref.target ||
            (!Codec::DoesTargetPropertyMatchAttr(prop, ref.property) &&
             StripWpfParensPropertyPath(prop) != StripWpfParensPropertyPath(ref.property))) continue;
        if (matchingTrack) return StoryError(error, "Matching timeline is ambiguous.");
        matchingTrack = true;
        if (TagOf(*timeline) != "DoubleAnimationUsingKeyFrames")
            return StoryError(error, "Only explicitly authored Double keyframes can be edited here.");
        float begin = 0.0f;
        if (!TimingLiteral(dom.GetAttributeValue(id, "BeginTime").value_or("0"), begin))
            return StoryError(error, "Unsupported BeginTime; use XAML source.");
        for (const auto keyId : timeline->children) {
            const auto* key = dom.GetElement(keyId);
            const auto when = dom.GetAttributeValue(keyId, "KeyTime");
            if (!key || !when || !dom.FindAttribute(keyId, "Value")) continue;
            float time = 0.0f;
            if (!TimingLiteral(*when, time) || std::fabs(begin + time - ref.absoluteSeconds) >= 0.0005f) continue;
            if (result >= 0) return StoryError(error, "Ambiguous keyframe time.");
            result = keyId;
        }
    }
    return result >= 0 || StoryError(error, "The selected keyframe is not an exact authored key. Save drafts first.");
}

} // namespace

std::optional<Curve> ParseCurve(std::string_view kind, std::string_view mode) {
    Curve curve;
    if (kind == "Keep") curve.kind = CurveKind::Keep;
    else if (kind == "Linear") curve.kind = CurveKind::Linear;
    else if (kind == "QuadraticEase") curve.kind = CurveKind::Quadratic;
    else if (kind == "CubicEase") curve.kind = CurveKind::Cubic;
    else if (kind == "SineEase") curve.kind = CurveKind::Sine;
    else if (kind == "BackEase") curve.kind = CurveKind::Back;
    else if (kind == "BounceEase") curve.kind = CurveKind::Bounce;
    else if (kind == "ElasticEase") curve.kind = CurveKind::Elastic;
    else if (kind == "ExponentialEase") curve.kind = CurveKind::Exponential;
    else return std::nullopt;
    if (mode == "EaseIn") curve.mode = CurveMode::In;
    else if (mode == "EaseOut") curve.mode = CurveMode::Out;
    else if (mode == "EaseInOut") curve.mode = CurveMode::InOut;
    else return std::nullopt;
    return curve;
}

const char* CurveName(CurveKind kind) noexcept {
    switch (kind) {
        case CurveKind::Keep: return "Keep";
        case CurveKind::Linear: return "Linear";
        case CurveKind::Quadratic: return "QuadraticEase";
        case CurveKind::Cubic: return "CubicEase";
        case CurveKind::Sine: return "SineEase";
        case CurveKind::Back: return "BackEase";
        case CurveKind::Bounce: return "BounceEase";
        case CurveKind::Elastic: return "ElasticEase";
        case CurveKind::Exponential: return "ExponentialEase";
        default: return "SourceOnly";
    }
}

const char* CurveModeName(CurveMode mode) noexcept {
    switch (mode) {
        case CurveMode::In: return "EaseIn";
        case CurveMode::InOut: return "EaseInOut";
        default: return "EaseOut";
    }
}

std::int32_t TransitionSourceNode(const StoryDom& dom, const TransitionRef& ref) {
    const auto* tr = dom.GetElement(ref.transitionId);
    const auto* container = tr ? dom.GetElement(tr->parentId) : nullptr;
    const auto* group = container ? dom.GetElement(container->parentId) : nullptr;
    if (!tr || !container || !group || TagOf(*container) != "VisualStateGroup.Transitions" ||
        group->id != ref.groupId || !InTimingScope(dom, *group, ref.scope) ||
        TimingGroupName(dom, group->id) != ref.group || !IsTransitionPair(dom, *tr, ref))
        return -1;
    const auto storyboard = StoryboardChild(dom, tr->id);
    return storyboard >= 0 ? storyboard : tr->id;
}

std::vector<TransitionRow> ListTransitions(const StoryDom& dom, std::int32_t scope) {
    std::vector<TransitionRow> rows;
    if (!dom.GetElement(scope)) return rows;
    for (const auto& group : dom.Elements()) {
        if (!InTimingScope(dom, group, scope)) continue;
        const auto name = TimingGroupName(dom, group.id);
        std::string owner;
        if (const auto* node = dom.GetElement(dom.GetElement(group.parentId)->parentId)) {
            owner = AssocName(dom, node->id);
            if (owner.empty()) owner = std::string(TagOf(*node));
            else owner.insert(0, "#");
        }
        for (const auto propertyId : group.children) {
            const auto* property = dom.GetElement(propertyId);
            if (!property || TagOf(*property) != "VisualStateGroup.Transitions") continue;
            for (const auto id : property->children) {
                const auto* element = dom.GetElement(id);
                if (!element || TagOf(*element) != "VisualTransition") continue;
                TransitionRef ref{scope, name,
                    std::string(dom.GetAttributeValue(id, "From").value_or("")),
                    std::string(dom.GetAttributeValue(id, "To").value_or("")), group.id, id};
                TransitionInfo info;
                const bool editable = ReadTransition(dom, ref, info, nullptr);
                const auto rawDuration = dom.GetAttributeValue(id, "GeneratedDuration");
                float duration = 0.0f;
                std::string durationLabel;
                if (rawDuration) durationLabel = TimingLiteral(*rawDuration, duration)
                    ? FormatFixedFloat(duration, 3) + "s" : "Source timing";
                const auto curve = ReadEaseChild(dom, id, "GeneratedEasingFunction").curve;
                rows.push_back({std::move(ref), owner, std::move(durationLabel), curve,
                    editable, StoryboardChild(dom, id) >= 0});
            }
        }
    }
    return rows;
}

bool ReadTransition(const StoryDom& dom, const TransitionRef& ref, TransitionInfo& info, std::string* error) {
    std::int32_t container, group, transition;
    info = {};
    if (!FindTransition(dom, ref, container, group, transition, error)) return false;
    info.exists = transition >= 0;
    if (!info.exists) return true;
    if (!TimingLiteral(dom.GetAttributeValue(transition, "GeneratedDuration").value_or("0"), info.duration))
        return StoryError(error, "This transition duration must be edited in XAML.");
    info.curve = ReadEaseChild(dom, transition, "GeneratedEasingFunction").curve;
    info.hasStoryboard = StoryboardChild(dom, transition) >= 0;
    return true;
}

bool EditTransition(StoryDom& dom, const TransitionRef& ref, float duration, Curve curve, std::string* error) {
    if (!std::isfinite(duration) || duration < 0.0f || duration > 300.0f)
        return StoryError(error, "Enter a transition duration from 0 to 300 seconds.");
    if (curve.kind == CurveKind::SourceOnly) return StoryError(error, "Unsupported easing.");
    auto work = dom;
    std::int32_t container, group, transition;
    if (!FindTransition(work, ref, container, group, transition, error)) return false;
    const auto durationText = FormatDurationTimeSpan(duration);
    if (transition >= 0) {
        TransitionInfo info;
        if (!ReadTransition(work, ref, info, error)) return false;
        // Preserve literal precision and formatting if only the curve changed.
        if (std::fabs(info.duration - duration) >= 0.0005f &&
            !work.SetAttributeInPlace(transition, "GeneratedDuration", durationText, error)) return false;
        if (!PatchEase(work, transition, "GeneratedEasingFunction", curve, error)) return false;
    } else {
        const auto prefix = Prefix(*work.GetElement(group));
        const auto tag = prefix + "VisualTransition";
        std::string xml = "<" + tag;
        if (!ref.from.empty()) xml += " From=\"" + aero::EncodeXmlAttributeValue(ref.from, '"') + "\"";
        if (!ref.to.empty()) xml += " To=\"" + aero::EncodeXmlAttributeValue(ref.to, '"') + "\"";
        xml += " GeneratedDuration=\"" + durationText + "\"";
        if (const auto ease = EaseXml(prefix, "VisualTransition", "GeneratedEasingFunction", curve); !ease.empty())
            xml += ">" + ease + "</" + tag + ">";
        else xml += "/>";
        if (container < 0) {
            const auto block = prefix + "VisualStateGroup.Transitions";
            xml = "<" + block + ">\n    " + xml + "\n</" + block + ">";
            if (!InsertMultilineChildClean(work, group, xml, true, error)) return false;
        } else if (!work.InsertChildInPlace(container, xml, 4u, error)) return false;
    }
    dom = std::move(work);
    return true;
}

bool DeleteTransition(StoryDom& dom, const TransitionRef& ref, std::string* error) {
    std::int32_t container, group, transition;
    if (!FindTransition(dom, ref, container, group, transition, error)) return false;
    if (transition < 0) return StoryError(error, "No matching transition exists to delete.");
    auto work = dom;
    if (!work.RemoveElementInPlace(transition, error)) return false;
    dom = std::move(work);
    return true;
}

bool ReadKey(const StoryDom& dom, const KeyRef& ref, Curve& curve, std::string* error) {
    std::int32_t id;
    if (!FindKey(dom, ref, id, error)) return false;
    const auto& node = *dom.GetElement(id);
    if (TagOf(node) == "LinearDoubleKeyFrame") curve = {CurveKind::Linear};
    else if (TagOf(node) == "EasingDoubleKeyFrame") curve = ReadEaseChild(dom, id, "EasingFunction").curve;
    else curve = {CurveKind::SourceOnly};
    return true;
}

bool EditKey(StoryDom& dom, const KeyRef& ref, Curve curve, std::string* error) {
    std::int32_t id;
    if (curve.kind == CurveKind::Keep || curve.kind == CurveKind::SourceOnly)
        return StoryError(error, "Choose an editable key interpolation.");
    if (!FindKey(dom, ref, id, error)) return false;
    Curve old;
    if (!ReadKey(dom, ref, old, error)) return false;
    if (old.kind == CurveKind::SourceOnly)
        return StoryError(error, "Preserved source-only keyframe. This curve must be edited in XAML.");
    auto work = dom;
    const auto& node = *work.GetElement(id);
    const auto ease = ReadEaseChild(work, id, "EasingFunction");
    const auto newTag = curve.kind == CurveKind::Linear ? "LinearDoubleKeyFrame" : "EasingDoubleKeyFrame";
    if (TagOf(node) != newTag && (node.children.size() != (ease.property >= 0 ? 1u : 0u) ||
        !TrimSv(node.innerText).empty() || work.FindAttribute(id, "EasingFunction"))) {
        return StoryError(error, "This keyframe contains extra authored data; edit its type in XAML.");
    }
    if (curve.kind == CurveKind::Linear) {
        if (!PatchEase(work, id, "EasingFunction", curve, error) || !RenameElement(work, id, newTag, error)) return false;
    } else {
        if (!RenameElement(work, id, newTag, error) || !PatchEase(work, id, "EasingFunction", curve, error)) return false;
    }
    dom = std::move(work);
    return true;
}

} // namespace xaml_timing
