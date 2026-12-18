#ifndef SIMULATOR_HTTP_IH_PROCESSORS_TARGET_VENUE_HPP_
#define SIMULATOR_HTTP_IH_PROCESSORS_TARGET_VENUE_HPP_

#include <pistache/http_defs.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "ih/current_venue.hpp"

namespace simulator::http {

struct LocalVenue {
  std::reference_wrapper<const CurrentVenue> venue;
};

struct ForeignVenue {
  std::string id;
};

struct VenueRequired {
  Pistache::Http::Code code;
  std::string body;
};

using TargetVenue = std::variant<LocalVenue, ForeignVenue, VenueRequired>;

[[nodiscard]]
auto resolve_target_venue(std::string requested_venue_id,
                          const std::optional<CurrentVenue>& current_venue,
                          std::string_view requested_action) -> TargetVenue;

}  // namespace simulator::http

#endif  // SIMULATOR_HTTP_IH_PROCESSORS_TARGET_VENUE_HPP_
