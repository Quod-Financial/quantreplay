#include "ih/processors/target_venue.hpp"

#include <pistache/http_defs.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "ih/utils/response_formatters.hpp"
#include "log/logging.hpp"

namespace simulator::http {

auto resolve_target_venue(std::string requested_venue_id,
                          const std::optional<CurrentVenue>& current_venue,
                          std::string_view requested_action) -> TargetVenue {
  if (!requested_venue_id.empty()) {
    log::info("{} for venue - {}", requested_action, requested_venue_id);
    if (current_venue.has_value() && requested_venue_id == current_venue->id) {
      return TargetVenue{std::in_place_type<LocalVenue>,
                         std::cref(*current_venue)};
    }
    return TargetVenue{std::in_place_type<ForeignVenue>,
                       std::move(requested_venue_id)};
  }

  if (current_venue.has_value()) {
    log::info("{} for current venue - {}", requested_action, current_venue->id);
    return TargetVenue{std::in_place_type<LocalVenue>,
                       std::cref(*current_venue)};
  }

  log::warn(
      "{} for current venue, rejected as the admin-only instance is not "
      "associated with a venue",
      requested_action);
  return TargetVenue{std::in_place_type<VenueRequired>,
                     Pistache::Http::Code::Not_Found,
                     format_venue_required_response()};
}

}  // namespace simulator::http
