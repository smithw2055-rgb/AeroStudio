#pragma once

#include "aero/compiler/XamlDom.hpp"
#include "aero/compiler/XamlSchemaDef.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

enum class XamlTrackValueKind : std::uint8_t {
    Double = 0,
    Color = 1,
    DiscreteObject = 2,
};

enum class XamlKeyFrameInterpKind : std::uint8_t {
    Linear = 0,
    Easing = 1,
    Spline = 2,
    Discrete = 3,
};

struct XamlKeySpline {
    float x1 = 0.22f;
    float y1 = 1.00f;
    float x2 = 0.36f;
    float y2 = 1.00f;
};

struct XamlAnimationKeyFrame {
    float timeSec = 0.0f;
    std::string value = "0";
    XamlKeyFrameInterpKind interp = XamlKeyFrameInterpKind::Spline;
    std::string easingTypeName = "CubicEase";
    std::string easingMode = "EaseOut";
    XamlKeySpline keySpline{};
};

struct XamlStoryboardTrack {
    std::string storyboardName = "Normal_Transition";
    std::string targetName;
    std::string targetProperty = "Opacity";
    XamlTrackValueKind valueKind = XamlTrackValueKind::Double;
    float beginTimeSec = 0.0f;
    bool autoReverse = false;
    bool repeatForever = false;
    XamlKeySpline trackSpline{};
    std::vector<XamlAnimationKeyFrame> keyFrames;
    std::int32_t elementId = -1;
};

struct XamlStoryboardSpec {
    std::string name = "Normal_Transition";
    bool autoReverse = false;
    bool repeatForever = false;
    std::vector<XamlStoryboardTrack> tracks;
    std::int32_t scopeElementId = -1;
    std::string visualStateGroup;
    std::string visualStateName;
    bool resourceStoryboard = false;
    std::int32_t elementId = -1;
    std::int32_t visualStateElementId = -1;
    float explicitDurationSec = 0.f;
    float durationSec = 0.f;
};

struct XamlVisualStateInfo {
    std::string groupName = "CommonStates";
    std::string stateName = "Normal";
    float transitionSec = 0.18f;
    std::string transitionLabel = "0.18s";
    std::int32_t stateElementId = -1;
    std::size_t setterCount = 0u;
};

struct XamlTriggerSetter {
    std::string property;
    std::string value;
    std::string targetName;
};

struct XamlTriggerInfo {
    int triggerIndex = 0;
    bool isDataTrigger = false;
    std::string kind = "Trigger"; // "Trigger" or "DataTrigger"
    std::string propOrBinding;
    std::string matchValue;
    std::string conditionText;
    std::string settersSummary;
    std::vector<XamlTriggerSetter> setters;
    std::int32_t elementId = -1;
};

class XamlVsmAndStoryboardCodec {
public:
    XamlVsmAndStoryboardCodec() = default;

    // 1. Multi-Keyframe Storyboard Parsing, Emission & Wire Codec
    [[nodiscard]] static std::vector<XamlStoryboardSpec> ParseStoryboardsFromDom(
        const aero::XamlDomDocument& dom);

    [[nodiscard]] static std::vector<XamlStoryboardTrack> ParseAllTracksFromDom(
        const aero::XamlDomDocument& dom);

    [[nodiscard]] static std::string EmitStoryboardXml(
        const XamlStoryboardSpec& spec,
        bool includeResourceKey = true);

    static bool UpsertStoryboardInDom(
        aero::XamlDomDocument& dom,
        std::string_view storyboardName,
        const std::vector<XamlStoryboardTrack>& tracks,
        std::string* outError = nullptr,
        std::int32_t scopeElementId = -1);

    // Staged changes against IDs in this exact DOM snapshot. Unmentioned nodes
    // never pass through the timeline codec.
    static bool CommitTimelineDraft(
        aero::XamlDomDocument& dom, std::int32_t storyboardId, std::int32_t stateId,
        std::string_view storyboardName, std::int32_t scope,
        const std::vector<XamlStoryboardTrack>& changes,
        const std::vector<std::int32_t>& removals, std::string* error = nullptr);

    // Single-keyframe Storyboard Recorder & Removal (never mutates base Local attributes)
    static bool RecordStoryboardKeyframe(
        aero::XamlDomDocument& dom,
        std::string_view storyboardName,
        std::int32_t targetElemId,
        std::string_view propName,
        float timeSec,
        std::string_view newValue,
        float epsilonSec = 0.015f,
        std::string* outError = nullptr,
        bool resourceOnly = false);

    static bool RemoveStoryboardKeyframe(
        aero::XamlDomDocument& dom,
        std::string_view storyboardName,
        std::int32_t targetElemId,
        std::string_view propName,
        float timeSec,
        float epsilonSec = 0.015f,
        std::string* outError = nullptr,
        bool resourceOnly = false);

    // Accurate VSM + Storyboard Animated Property Detection (Inspector sourceKind == 5)
    [[nodiscard]] static bool DoesTargetPropertyMatchAttr(
        std::string_view targetProperty,
        std::string_view attrName) noexcept;

    [[nodiscard]] static std::vector<std::string> CollectAnimatedPropertyPathsForElement(
        const aero::XamlDomDocument& dom,
        std::int32_t elemId);

    [[nodiscard]] static bool IsElementPropertyAnimated(
        const aero::XamlDomDocument& dom,
        std::int32_t elemId,
        std::string_view attrName) noexcept;

    // Semicolon/pipe wire encoding for UI round-trip (`EncodeTracksSpec` / `DecodeTracksSpec`)
    [[nodiscard]] static std::string EncodeTracksSpec(const std::vector<XamlStoryboardTrack>& tracks);
    [[nodiscard]] static std::vector<XamlStoryboardTrack> DecodeTracksSpec(
        std::string_view tracksSpec,
        std::string_view defaultSplineSpec = {});

    [[nodiscard]] static std::string FormatTrackKeysSpec(const XamlStoryboardTrack& track);
    [[nodiscard]] static std::string FormatKeySplineSpec(const XamlKeySpline& spline);
    [[nodiscard]] static XamlKeySpline ParseKeySplineSpec(std::string_view splineSpec);
    [[nodiscard]] static const char* TrackValueKindToString(XamlTrackValueKind kind) noexcept;
    [[nodiscard]] static XamlTrackValueKind ParseTrackValueKind(
        std::string_view kindStr,
        std::string_view targetProperty = {}) noexcept;

    // 2. True VSM Red-Frame Delta Recorder & Instant State Preview
    static bool RecordVisualStateProperty(
        aero::XamlDomDocument& dom,
        std::int32_t rootOrTemplateId,
        std::string_view groupName,
        std::string_view stateName,
        float transitionSec,
        std::int32_t targetElemId,
        std::string_view propName,
        std::string_view newValue,
        std::string* outError = nullptr);

    static bool AddVisualState(
        aero::XamlDomDocument& dom,
        std::int32_t rootOrTemplateId,
        std::string_view groupName,
        std::string_view stateName,
        float transitionSec = 0.18f,
        std::string* outError = nullptr);

    static bool RemoveVisualState(
        aero::XamlDomDocument& dom,
        std::int32_t rootOrTemplateId,
        std::string_view groupName,
        std::string_view stateName,
        std::string* outError = nullptr);

    [[nodiscard]] static std::vector<XamlVisualStateInfo> ListVisualStates(
        const aero::XamlDomDocument& dom,
        std::int32_t scopeRootId = -1);

    [[nodiscard]] static std::string BuildPreviewXamlForVisualState(
        const aero::XamlDomDocument& dom,
        std::string_view groupName,
        std::string_view stateName,
        std::int32_t scopeRootId = -1);

    [[nodiscard]] static std::string BuildPreviewXamlForVisualStates(
        const aero::XamlDomDocument& dom,
        const std::vector<std::pair<std::string, std::string>>& groupStates,
        std::int32_t scopeRootId = -1);

    // 3. Real DOM Triggers & No-Code Interaction Actions (<Style.Triggers> / <ControlTemplate.Triggers>) CRUD
    [[nodiscard]] static std::vector<XamlTriggerInfo> ListTriggers(
        const aero::XamlDomDocument& dom,
        std::int32_t elemId = -1);

    static bool UpsertTrigger(
        aero::XamlDomDocument& dom,
        std::int32_t elemId,
        bool isDataTrigger,
        std::string_view propOrBinding,
        std::string_view matchValue,
        std::string_view setterProp,
        std::string_view setterValue,
        std::string* outError = nullptr);

    static bool UpsertTriggerAction(
        aero::XamlDomDocument& dom,
        std::int32_t elemId,
        bool isDataTrigger,
        std::string_view propOrBinding,
        std::string_view matchValue,
        std::string_view actionKind,
        std::string_view actionTarget,
        std::string* outError = nullptr);

    static bool RemoveTrigger(
        aero::XamlDomDocument& dom,
        std::int32_t elemId,
        int triggerIndex,
        std::string* outError = nullptr);
};

} // namespace aero_studio
