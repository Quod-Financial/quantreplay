#ifndef SIMULATOR_HTTP_IH_PROCESSORS_POST_PROCESSOR_HPP_
#define SIMULATOR_HTTP_IH_PROCESSORS_POST_PROCESSOR_HPP_

#include <pistache/http.h>
#include <pistache/router.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "ih/controllers/datasource_controller.hpp"
#include "ih/controllers/generator_controller.hpp"
#include "ih/controllers/ladder_controller.hpp"
#include "ih/controllers/listing_controller.hpp"
#include "ih/controllers/price_seed_controller.hpp"
#include "ih/controllers/setting_controller.hpp"
#include "ih/controllers/trading_controller.hpp"
#include "ih/controllers/venue_controller.hpp"
#include "ih/current_venue.hpp"
#include "ih/redirect/redirection_processor.hpp"
#include "ih/redirect/result.hpp"

namespace simulator::http {

class PostProcessor {
 public:
  virtual ~PostProcessor() = default;

  virtual auto add_venue(const Pistache::Rest::Request& request,
                         Pistache::Http::ResponseWriter response) -> void = 0;

  virtual auto add_listing(const Pistache::Rest::Request& request,
                           Pistache::Http::ResponseWriter response) -> void = 0;

  virtual auto add_data_source(const Pistache::Rest::Request& request,
                               Pistache::Http::ResponseWriter response)
      -> void = 0;

  virtual auto add_price_seed(const Pistache::Rest::Request& request,
                              Pistache::Http::ResponseWriter response)
      -> void = 0;

  virtual auto sync_price_seeds(const Pistache::Rest::Request& request,
                                Pistache::Http::ResponseWriter response)
      -> void = 0;

  virtual auto stop_order_gen(const Pistache::Rest::Request& request,
                              Pistache::Http::ResponseWriter response)
      -> void = 0;

  virtual auto start_order_gen(const Pistache::Rest::Request& request,
                               Pistache::Http::ResponseWriter response)
      -> void = 0;

  virtual auto halt_phase(const Pistache::Rest::Request& request,
                          Pistache::Http::ResponseWriter response) -> void = 0;

  virtual auto resume_phase(const Pistache::Rest::Request& request,
                            Pistache::Http::ResponseWriter response)
      -> void = 0;

  virtual auto handle_store_request(const Pistache::Rest::Request& request,
                                    Pistache::Http::ResponseWriter response)
      -> void = 0;

  virtual auto handle_recover_request(const Pistache::Rest::Request& request,
                                      Pistache::Http::ResponseWriter response)
      -> void = 0;

  virtual auto reset_app(const Pistache::Rest::Request& request,
                         Pistache::Http::ResponseWriter response) -> void = 0;

  virtual auto publish_quote(const Pistache::Rest::Request& request,
                             Pistache::Http::ResponseWriter response)
      -> void = 0;
};

class PostProcessorImpl : public PostProcessor {
 public:
  PostProcessorImpl(std::shared_ptr<redirect::RedirectionProcessor> redirector,
                    std::shared_ptr<DatasourceController> datasource_controller,
                    std::shared_ptr<GeneratorController> generator_controller,
                    std::shared_ptr<ListingController> listing_controller,
                    std::shared_ptr<PriceSeedController> price_seed_controller,
                    std::shared_ptr<LadderController> ladder_controller,
                    std::shared_ptr<SettingController> setting_controller,
                    std::shared_ptr<TradingController> trading_controller,
                    std::shared_ptr<VenueController> venue_controller,
                    std::optional<CurrentVenue> current_venue);

  auto add_venue(const Pistache::Rest::Request& request,
                 Pistache::Http::ResponseWriter response) -> void override;

  auto add_listing(const Pistache::Rest::Request& request,
                   Pistache::Http::ResponseWriter response) -> void override;

  auto add_data_source(const Pistache::Rest::Request& request,
                       Pistache::Http::ResponseWriter response)
      -> void override;

  auto add_price_seed(const Pistache::Rest::Request& request,
                      Pistache::Http::ResponseWriter response) -> void override;

  auto sync_price_seeds(const Pistache::Rest::Request& request,
                        Pistache::Http::ResponseWriter response)
      -> void override;

  auto stop_order_gen(const Pistache::Rest::Request& request,
                      Pistache::Http::ResponseWriter response) -> void override;

  auto start_order_gen(const Pistache::Rest::Request& request,
                       Pistache::Http::ResponseWriter response)
      -> void override;

  auto halt_phase(const Pistache::Rest::Request& request,
                  Pistache::Http::ResponseWriter response) -> void override;

  auto resume_phase(const Pistache::Rest::Request& request,
                    Pistache::Http::ResponseWriter response) -> void override;

  auto handle_store_request(const Pistache::Rest::Request& request,
                            Pistache::Http::ResponseWriter response)
      -> void override;

  auto handle_recover_request(const Pistache::Rest::Request& request,
                              Pistache::Http::ResponseWriter response)
      -> void override;

  auto reset_app(const Pistache::Rest::Request& request,
                 Pistache::Http::ResponseWriter response) -> void override;

  auto publish_quote(const Pistache::Rest::Request& request,
                     Pistache::Http::ResponseWriter response) -> void override;

 private:
  auto process_venue_request(
      const Pistache::Rest::Request& request,
      Pistache::Http::ResponseWriter& response,
      std::string_view requested_action,
      const std::function<void(const CurrentVenue&)>& process_locally) const
      -> void;

  static auto respond(const Pistache::Rest::Request& request,
                      Pistache::Http::ResponseWriter& response,
                      Pistache::Http::Code code,
                      const std::string& body) -> void;

  auto redirect(const Pistache::Rest::Request& request,
                const std::string& instance_id) const -> redirect::Result;

  std::shared_ptr<redirect::RedirectionProcessor> redirector_;

  std::shared_ptr<DatasourceController> datasource_controller_;
  std::shared_ptr<GeneratorController> generator_controller_;
  std::shared_ptr<ListingController> listing_controller_;
  std::shared_ptr<PriceSeedController> price_seed_controller_;
  std::shared_ptr<LadderController> ladder_controller_;
  std::shared_ptr<SettingController> setting_controller_;
  std::shared_ptr<TradingController> trading_controller_;
  std::shared_ptr<VenueController> venue_controller_;
  std::optional<CurrentVenue> current_venue_;
};

}  // namespace simulator::http

#endif  // SIMULATOR_HTTP_IH_PROCESSORS_POST_PROCESSOR_HPP_