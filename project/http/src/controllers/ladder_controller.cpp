#include "ih/controllers/ladder_controller.hpp"

#include <fmt/format.h>
#include <pistache/http_defs.h>

#include <exception>
#include <optional>
#include <string>
#include <utility>

#include "core/domain/attributes.hpp"
#include "ih/marshalling/json/detail/keys.hpp"
#include "ih/marshalling/json/ladder.hpp"
#include "ih/utils/response_formatters.hpp"
#include "log/logging.hpp"
#include "middleware/routing/errors.hpp"
#include "middleware/routing/trading_admin_channel.hpp"
#include "protocol/admin/ladder.hpp"

namespace simulator::http {
namespace {

using Code = Pistache::Http::Code;

[[nodiscard]]
auto make_published_response(const LadderId& ladder_id)
    -> LadderController::Result {
  return {Code::Created,
          format_response(json::quote_key::QuoteId, ladder_id.value())};
}

[[nodiscard]]
auto make_refused_response(Code code, const std::string& reason)
    -> LadderController::Result {
  return {code,
          format_result_response(
              fmt::format("Failed to publish the Quote: {}", reason))};
}

[[nodiscard]]
auto make_unprocessed_response() -> LadderController::Result {
  return {Code::Internal_Server_Error,
          format_result_response("Failed to process the request.")};
}

[[nodiscard]]
auto make_response(const protocol::LadderPublicationReply& reply)
    -> LadderController::Result {
  using ReplyResult = protocol::LadderPublicationReply::Result;

  if (reply.result.has_value()) {
    switch (*reply.result) {
      case ReplyResult::Published:
        if (reply.ladder_id.has_value()) {
          return make_published_response(*reply.ladder_id);
        }
        break;
      case ReplyResult::ListingNotFound:
        return make_refused_response(Code::Not_Found, reply.error_message);
      case ReplyResult::AmbiguousListing:
        return make_refused_response(Code::Conflict, reply.error_message);
      case ReplyResult::InvalidRequest:
        return make_refused_response(Code::Bad_Request, reply.error_message);
    }
  }
  return make_unprocessed_response();
}

[[nodiscard]]
auto make_response(const protocol::LadderCancellationReply& reply)
    -> LadderController::Result {
  using ReplyResult = protocol::LadderCancellationReply::Result;

  if (reply.result.has_value()) {
    switch (*reply.result) {
      case ReplyResult::Cancelled:
        return {Code::No_Content, std::string{}};
      case ReplyResult::LadderNotFound:
        return {Code::Not_Found,
                format_result_response(
                    "Failed to cancel the Quote: quote not found")};
    }
  }
  return make_unprocessed_response();
}

}  // namespace

auto LadderControllerImpl::publication_venue_id(const std::string& body) const
    -> std::optional<std::string> {
  json::LadderPublication publication;
  try {
    json::LadderUnmarshaller::unmarshall(body, publication);
  } catch (const std::exception&) {
    return std::nullopt;
  }
  return std::make_optional(std::move(publication.venue_id));
}

auto LadderControllerImpl::publish_ladder(const std::string& body) const
    -> Result {
  json::LadderPublication publication;
  try {
    json::LadderUnmarshaller::unmarshall(body, publication);
  } catch (const std::exception& exception) {
    log::warn("failed to unmarshall a Quote: {}", exception.what());
    return {Code::Bad_Request,
            format_result_response(
                fmt::format("Bad request: {}", exception.what()))};
  }
  return publish(publication);
}

auto LadderControllerImpl::publish(const json::LadderPublication& publication)
    -> Result {
  protocol::LadderPublicationReply reply;
  try {
    middleware::send_admin_request(publication.request, reply);
  } catch (const middleware::ChannelUnboundError&) {
    log::err("failed to send request {}", publication.request);
  }
  return make_response(reply);
}

auto LadderControllerImpl::cancel_ladder(const LadderId& ladder_id) const
    -> Result {
  const protocol::LadderCancellationRequest request{.ladder_id = ladder_id};
  protocol::LadderCancellationReply reply;
  try {
    middleware::send_admin_request(request, reply);
  } catch (const middleware::ChannelUnboundError&) {
    log::err("failed to send request {}", request);
  }
  return make_response(reply);
}

}  // namespace simulator::http
