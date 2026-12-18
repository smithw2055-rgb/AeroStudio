#pragma once

#include "aero/compiler/XamlDom.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace aero_studio::xaml_ops {

// Preview-only: materialize the isolated template's own visual tree against
// one representative row of its actual consumer while preserving node names.
[[nodiscard]] std::optional<std::string> BuildIsolatedItemPreview(
    std::string_view visual, const aero::XamlDomDocument& consumerDocument,
    std::int32_t consumerId, std::string_view designJson);

} // namespace aero_studio::xaml_ops
