#ifndef SIMULATOR_HTTP_IH_PROCESSORS_PATH_PARAMETERS_HPP_
#define SIMULATOR_HTTP_IH_PROCESSORS_PATH_PARAMETERS_HPP_

#include <pistache/router.h>

#include <string>

#include "ih/data_bridge/venue_listing_key.hpp"

namespace simulator::http {

[[nodiscard]]
auto decode_path_parameter(const Pistache::Rest::Request& request,
                           const std::string& name) -> std::string;

[[nodiscard]]
auto decode_venue_listing_key(const Pistache::Rest::Request& request)
    -> data_bridge::VenueListingKey;

}  // namespace simulator::http

#endif  // SIMULATOR_HTTP_IH_PROCESSORS_PATH_PARAMETERS_HPP_
