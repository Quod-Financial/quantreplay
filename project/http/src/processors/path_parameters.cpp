#include "ih/processors/path_parameters.hpp"

#include <httplib.h>
#include <pistache/router.h>

#include <string>

#include "ih/data_bridge/venue_listing_key.hpp"

namespace simulator::http {

auto decode_path_parameter(const Pistache::Rest::Request& request,
                           const std::string& name) -> std::string {
  return httplib::detail::decode_url(request.param(name).as<std::string>(),
                                     false);
}

auto decode_venue_listing_key(const Pistache::Rest::Request& request)
    -> data_bridge::VenueListingKey {
  return data_bridge::VenueListingKey{
      .venue_id = decode_path_parameter(request, ":venueId"),
      .symbol = decode_path_parameter(request, ":symbol")};
}

}  // namespace simulator::http
