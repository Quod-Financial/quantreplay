#include "ih/processors/delete_processor.hpp"

#include <fmt/format.h>
#include <pistache/http_defs.h>
#include <pistache/router.h>

#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "core/domain/attributes.hpp"
#include "core/tools/overload.hpp"
#include "ih/processors/target_venue.hpp"
#include "log/logging.hpp"

namespace simulator::http {

DeleteProcessorImpl::DeleteProcessorImpl(
    std::shared_ptr<redirect::RedirectionProcessor> redirector,
    std::shared_ptr<PriceSeedController> price_seed_controller,
    std::shared_ptr<LadderController> ladder_controller,
    std::optional<CurrentVenue> current_venue) noexcept
    : redirector_{std::move(redirector)},
      price_seed_controller_{std::move(price_seed_controller)},
      ladder_controller_{std::move(ladder_controller)},
      current_venue_{std::move(current_venue)} {}

auto DeleteProcessorImpl::delete_price_seed(
    const Pistache::Rest::Request& request,
    Pistache::Http::ResponseWriter response) -> void {
  auto id = request.param(":id").as<std::uint64_t>();
  log::info("requested delete of the price seed - {}", id);

  auto [code, body] = price_seed_controller_->delete_price_seed(id);
  respond(request, response, code, body);
}

auto DeleteProcessorImpl::cancel_quote(const Pistache::Rest::Request& request,
                                       Pistache::Http::ResponseWriter response)
    -> void {
  const LadderId ladder_id{request.param(":quoteId").as<std::string>()};
  std::visit(
      core::overload(
          [&](const LocalVenue& /*local*/) {
            const auto [code, body] =
                ladder_controller_->cancel_ladder(ladder_id);
            respond(request, response, code, body);
          },
          [&](const ForeignVenue& foreign) {
            const auto redirect_response = redirector_->redirect_to_venue(
                foreign.id, request.method(), request.resource(), std::nullopt);
            respond(request,
                    response,
                    redirect_response.http_code(),
                    redirect_response.body_content());
          },
          [&](const VenueRequired& rejection) {
            respond(request, response, rejection.code, rejection.body);
          }),
      resolve_target_venue(
          request.query().get("venueId").value_or(std::string{}),
          current_venue_,
          fmt::format("requested cancellation of the `{}' quote",
                      ladder_id.value())));
}

auto DeleteProcessorImpl::respond(const Pistache::Rest::Request& request,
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

}  // namespace simulator::http
