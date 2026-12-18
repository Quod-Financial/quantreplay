#include "ih/processors/post_processor.hpp"

#include <pistache/http_defs.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "core/tools/overload.hpp"
#include "ih/processors/target_venue.hpp"
#include "ih/redirect/redirection_processor.hpp"
#include "log/logging.hpp"

namespace simulator::http {

PostProcessorImpl::PostProcessorImpl(
    std::shared_ptr<redirect::RedirectionProcessor> redirector,
    std::shared_ptr<DatasourceController> datasource_controller,
    std::shared_ptr<GeneratorController> generator_controller,
    std::shared_ptr<ListingController> listing_controller,
    std::shared_ptr<PriceSeedController> price_seed_controller,
    std::shared_ptr<LadderController> ladder_controller,
    std::shared_ptr<SettingController> setting_controller,
    std::shared_ptr<TradingController> trading_controller,
    std::shared_ptr<VenueController> venue_controller,
    std::optional<CurrentVenue> current_venue)
    : redirector_{std::move(redirector)},
      datasource_controller_{std::move(datasource_controller)},
      generator_controller_{std::move(generator_controller)},
      listing_controller_{std::move(listing_controller)},
      price_seed_controller_{std::move(price_seed_controller)},
      ladder_controller_{std::move(ladder_controller)},
      setting_controller_{std::move(setting_controller)},
      trading_controller_{std::move(trading_controller)},
      venue_controller_{std::move(venue_controller)},
      current_venue_{std::move(current_venue)} {}

auto PostProcessorImpl::add_venue(const Pistache::Rest::Request& request,
                                  Pistache::Http::ResponseWriter response)
    -> void {
  log::info("requested insert of the new venue");

  auto [code, body] = venue_controller_->insert_venue(request.body());
  respond(request, response, code, body);
}

auto PostProcessorImpl::add_listing(const Pistache::Rest::Request& request,
                                    Pistache::Http::ResponseWriter response)
    -> void {
  log::info("requested insert of the new listing");

  auto [code, body] = listing_controller_->insert_listing(request.body());
  respond(request, response, code, body);
}

auto PostProcessorImpl::add_data_source(const Pistache::Rest::Request& request,
                                        Pistache::Http::ResponseWriter response)
    -> void {
  log::info("requested insert of the new datasource");

  auto [code, body] = datasource_controller_->insert_datasource(request.body());
  respond(request, response, code, body);
}

auto PostProcessorImpl::add_price_seed(const Pistache::Rest::Request& request,
                                       Pistache::Http::ResponseWriter response)
    -> void {
  log::info("requested insert of the new price seed");

  auto [code, body] = price_seed_controller_->insert_price_seed(request.body());
  respond(request, response, code, body);
}

auto PostProcessorImpl::sync_price_seeds(
    const Pistache::Rest::Request& request,
    Pistache::Http::ResponseWriter response) -> void {
  log::info("received a request to synchronize price seeds");

  auto [code, body] = price_seed_controller_->sync_price_seeds();
  respond(request, response, code, body);
}

auto PostProcessorImpl::stop_order_gen(const Pistache::Rest::Request& request,
                                       Pistache::Http::ResponseWriter response)
    -> void {
  process_venue_request(request,
                        response,
                        "requested to stop order generation",
                        [&](const CurrentVenue& /*venue*/) {
                          const auto [code, body] =
                              generator_controller_->stop_generation();
                          respond(request, response, code, body);
                        });
}

auto PostProcessorImpl::start_order_gen(const Pistache::Rest::Request& request,
                                        Pistache::Http::ResponseWriter response)
    -> void {
  process_venue_request(
      request,
      response,
      "requested to start order generation",
      [&](const CurrentVenue& /*venue*/) {
        const auto [code, body] =
            generator_controller_->start_generation(request.body());
        respond(request, response, code, body);
      });
}

auto PostProcessorImpl::halt_phase(const Pistache::Rest::Request& request,
                                   Pistache::Http::ResponseWriter response)
    -> void {
  process_venue_request(request,
                        response,
                        "requested halt current market phase",
                        [&](const CurrentVenue& /*venue*/) {
                          const auto [code, body] =
                              trading_controller_->halt(request.body());
                          respond(request, response, code, body);
                        });
}

auto PostProcessorImpl::resume_phase(const Pistache::Rest::Request& request,
                                     Pistache::Http::ResponseWriter response)
    -> void {
  process_venue_request(request,
                        response,
                        "requested resume the phase that was halted",
                        [&](const CurrentVenue& /*venue*/) {
                          const auto [code, body] =
                              trading_controller_->resume(request.body());
                          respond(request, response, code, body);
                        });
}

auto PostProcessorImpl::handle_store_request(
    const Pistache::Rest::Request& request,
    Pistache::Http::ResponseWriter response) -> void {
  process_venue_request(request,
                        response,
                        "requested to store market state",
                        [&](const CurrentVenue& /*venue*/) {
                          const auto [code, body] =
                              trading_controller_->store_market_state();
                          respond(request, response, code, body);
                        });
}

auto PostProcessorImpl::handle_recover_request(
    const Pistache::Rest::Request& request,
    Pistache::Http::ResponseWriter response) -> void {
  process_venue_request(request,
                        response,
                        "requested to recover market state",
                        [&](const CurrentVenue& /*venue*/) {
                          const auto [code, body] =
                              trading_controller_->recover_market_state();
                          respond(request, response, code, body);
                        });
}

auto PostProcessorImpl::reset_app(const Pistache::Rest::Request& request,
                                  Pistache::Http::ResponseWriter response)
    -> void {
  process_venue_request(request,
                        response,
                        "requested to reset application state",
                        [&](const CurrentVenue& venue) {
                          log::info("before reset_app_state()");
                          const auto [code, body] =
                              venue.app_controller->ready_to_reset();

                          respond(request, response, code, body);
                          if (code == Pistache::Http::Code::Ok) {
                            venue.app_controller->reset_app_state();
                          }
                        });
}

auto PostProcessorImpl::publish_quote(const Pistache::Rest::Request& request,
                                      Pistache::Http::ResponseWriter response)
    -> void {
  log::info("requested publication of a new quote");

  const auto venue_id =
      ladder_controller_->publication_venue_id(request.body());
  if (venue_id.has_value() &&
      (!current_venue_.has_value() || *venue_id != current_venue_->id)) {
    const auto redirect_response = redirect(request, *venue_id);
    respond(request,
            response,
            redirect_response.http_code(),
            redirect_response.body_content());
  } else {
    const auto [code, body] =
        ladder_controller_->publish_ladder(request.body());
    respond(request, response, code, body);
  }
}

auto PostProcessorImpl::process_venue_request(
    const Pistache::Rest::Request& request,
    Pistache::Http::ResponseWriter& response,
    std::string_view requested_action,
    const std::function<void(const CurrentVenue&)>& process_locally) const
    -> void {
  std::visit(
      core::overload(
          [&](const LocalVenue& local) { process_locally(local.venue); },
          [&](const ForeignVenue& foreign) {
            const auto redirect_response = redirect(request, foreign.id);
            respond(request,
                    response,
                    redirect_response.http_code(),
                    redirect_response.body_content());
          },
          [&](const VenueRequired& rejection) {
            respond(request, response, rejection.code, rejection.body);
          }),
      resolve_target_venue(request.hasParam(":venueId")
                               ? request.param(":venueId").as<std::string>()
                               : std::string{},
                           current_venue_,
                           requested_action));
}

auto PostProcessorImpl::respond(const Pistache::Rest::Request& request,
                                Pistache::Http::ResponseWriter& response,
                                Pistache::Http::Code code,
                                const std::string& body) -> void {
  log::debug("sending response on {} {} from {}:{} with code: {} ({})",
             Pistache::Http::methodString(request.method()),
             request.resource(),
             request.address().host(),
             static_cast<std::uint16_t>(request.address().port()),
             Pistache::Http::codeString(code),
             static_cast<int>(code));

  response.send(code, body);
}

auto PostProcessorImpl::redirect(const Pistache::Rest::Request& request,
                                 const std::string& instance_id) const
    -> redirect::Result {
  assert(redirector_);
  return redirector_->redirect_to_venue(
      instance_id,
      request.method(),
      request.resource(),
      request.body().empty() ? std::nullopt
                             : std::make_optional(request.body()));
}

}  // namespace simulator::http
