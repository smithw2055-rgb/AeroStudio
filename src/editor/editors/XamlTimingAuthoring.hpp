#pragma once

#include "aero/compiler/XamlDom.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio::xaml_timing {

enum class CurveKind { Keep, Linear, Quadratic, Cubic, Sine, Back, Bounce, Elastic, Exponential, SourceOnly };
enum class CurveMode { In, Out, InOut };

struct Curve {
    CurveKind kind = CurveKind::Keep;
    CurveMode mode = CurveMode::Out;
};

struct TransitionRef {
    std::int32_t scope = -1;
    std::string group;
    std::string from; // Empty endpoint is the real wildcard slot.
    std::string to;
    std::int32_t groupId = -1;
    std::int32_t transitionId = -1;
};

struct TransitionInfo {
    bool exists = false;
    bool hasStoryboard = false;
    float duration = 0.0f;
    Curve curve{CurveKind::Linear};
};

struct TransitionRow {
    TransitionRef ref;
    std::string owner;
    std::string duration;
    Curve curve{CurveKind::Linear};
    bool editable = false;
    bool customStoryboard = false;
};

struct KeyRef {
    std::int32_t scope = -1;
    std::string storyboard;
    std::string target;
    std::string property;
    float absoluteSeconds = 0.0f;
    std::int32_t storyboardId = -1;
    std::int32_t trackId = -1;
};

std::optional<Curve> ParseCurve(std::string_view kind, std::string_view mode);
const char* CurveName(CurveKind kind) noexcept;
const char* CurveModeName(CurveMode mode) noexcept;
std::vector<TransitionRow> ListTransitions(const aero::XamlDomDocument&, std::int32_t scope);
std::int32_t TransitionSourceNode(const aero::XamlDomDocument&, const TransitionRef&);
bool ReadTransition(const aero::XamlDomDocument&, const TransitionRef&, TransitionInfo&, std::string*);
bool EditTransition(aero::XamlDomDocument&, const TransitionRef&, float duration, Curve, std::string*);
bool DeleteTransition(aero::XamlDomDocument&, const TransitionRef&, std::string*);
bool ReadKey(const aero::XamlDomDocument&, const KeyRef&, Curve&, std::string*);
bool EditKey(aero::XamlDomDocument&, const KeyRef&, Curve, std::string*);

} // namespace aero_studio::xaml_timing
