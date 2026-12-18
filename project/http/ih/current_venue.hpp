#ifndef SIMULATOR_HTTP_IH_CURRENT_VENUE_HPP_
#define SIMULATOR_HTTP_IH_CURRENT_VENUE_HPP_

#include <memory>
#include <string>

#include "ih/controllers/app_controller.hpp"
#include "ih/controllers/fix_session_controller.hpp"

namespace simulator::http {

struct CurrentVenue {
  std::string id;
  std::shared_ptr<AppController> app_controller;
  std::shared_ptr<FixSessionController> fix_session_controller;
};

}  // namespace simulator::http

#endif  // SIMULATOR_HTTP_IH_CURRENT_VENUE_HPP_
