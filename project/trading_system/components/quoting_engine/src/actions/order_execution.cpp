#include <optional>
#include <string_view>
#include <utility>
#include <variant>

#include "common/attributes.hpp"
#include "common/order_rejects.hpp"
#include "core/domain/attributes.hpp"
#include "idgen/order_id.hpp"
#include "idgen/order_reject_ids.hpp"
#include "idgen/venue_order_identity.hpp"
#include "ih/actions/ladder_actions.hpp"
#include "ih/ladders/execution_failure.hpp"
#include "ih/ladders/ladder_book.hpp"
#include "ih/orders/execution_lookup.hpp"
#include "ih/orders/ladder_order.hpp"
#include "log/logging.hpp"
#include "middleware/routing/trading_reply_channel.hpp"
#include "protocol/app/execution_report.hpp"
#include "protocol/app/order_placement_confirmation.hpp"
#include "protocol/app/order_placement_request.hpp"
#include "protocol/types/session.hpp"

namespace simulator::trading_system::quoting_engine {
namespace {

constexpr std::string_view GeneratorOrdersNotSupportedReason{
    "orders of the generator are not supported on a quoting listing"};

[[nodiscard]]
constexpr auto describe(ExecutionFailure failure) -> std::string_view {
  switch (failure) {
    case ExecutionFailure::NoExecutableQuote:
      return "no executable quote";
    case ExecutionFailure::QuoteNotFound:
      return "quote not found";
    case ExecutionFailure::QuoteAlreadyExecuted:
      return "quote already executed by this client";
    case ExecutionFailure::QuantityNotPositive:
      return "order quantity must be positive";
    case ExecutionFailure::NoFacingLevels:
      return "quote has no levels facing the order side";
    case ExecutionFailure::QuantityExceedsQuote:
      return "quantity exceeds the quote";
    case ExecutionFailure::PriceMismatch:
      return "price does not match the quote level";
    case ExecutionFailure::QuantityOutsideLevelRange:
      return "quantity is outside the quote level range";
  }
  return "quote execution failed";
}

[[nodiscard]]
auto identify_client(const protocol::Session& session)
    -> std::optional<ClientId> {
  const auto* fix_session = std::get_if<protocol::fix::Session>(&session.value);
  if (fix_session == nullptr) {
    return std::nullopt;
  }
  return std::make_optional<ClientId>(fix_session->sender_comp_id.value());
}

template <typename Report>
[[nodiscard]]
auto make_report(const protocol::OrderPlacementRequest& request,
                 VenueOrderId venue_order_id,
                 ExecutionId execution_id) -> Report {
  Report report{request.session};
  report.instrument = request.instrument;
  report.parties = request.parties;
  report.client_order_id = request.client_order_id;
  report.venue_order_id = std::move(venue_order_id);
  report.execution_id = std::move(execution_id);
  report.order_price = request.order_price;
  report.order_quantity = request.order_quantity;
  report.short_sale_exempt_reason = request.short_sale_exempt_reason;
  report.side = request.side;
  report.order_type = request.order_type;
  return report;
}

[[nodiscard]]
auto make_fill(const protocol::OrderPlacementRequest& request,
               OrderQuantity quantity,
               ExecutionPrice price,
               VenueOrderId venue_order_id,
               ExecutionId execution_id) -> protocol::ExecutionReport {
  auto report = make_report<protocol::ExecutionReport>(
      request, std::move(venue_order_id), std::move(execution_id));
  report.execution_type = ExecutionType::Option::OrderTraded;
  report.order_status = OrderStatus::Option::Filled;
  report.execution_price = price;
  report.average_price = AveragePrice{price.primary_attribute()};
  report.executed_quantity = ExecutedQuantity{quantity.primary_attribute()};
  report.cum_executed_quantity =
      CumExecutedQuantity{quantity.primary_attribute()};
  report.leaves_quantity = LeavesQuantity{0.0};
  return report;
}

[[nodiscard]]
auto find_execution(const LadderBook& ladders,
                    const LadderOrder& order,
                    const ClientId& client) -> ExecutionLookup {
  if (order.quoted_level.has_value()) {
    return find_previously_quoted_execution(ladders,
                                            client,
                                            order.side,
                                            order.quantity,
                                            order.quoted_level->price,
                                            order.quoted_level->level_id);
  }
  return find_market_execution(ladders, client, order.side, order.quantity);
}

auto send_placement_confirmation(const protocol::OrderPlacementRequest& request,
                                 idgen::VenueOrderIdentity& identity) -> void {
  auto confirmation = make_report<protocol::OrderPlacementConfirmation>(
      request,
      identity.venue_order_id(),
      idgen::generate_execution_id(identity));
  log::debug("sending - {}", confirmation);
  middleware::send_trading_reply(std::move(confirmation));
}

auto send_execution_report(const protocol::OrderPlacementRequest& request,
                           OrderQuantity quantity,
                           ExecutionPrice price,
                           idgen::VenueOrderIdentity& identity) -> void {
  auto report = make_fill(request,
                          quantity,
                          price,
                          identity.venue_order_id(),
                          idgen::generate_execution_id(identity));
  log::debug("sending - {}", report);
  middleware::send_trading_reply(std::move(report));
}

auto reject(idgen::OrderIdContext& order_ids,
            const protocol::OrderPlacementRequest& request,
            std::string_view reason) -> void {
  auto [venue_order_id, execution_id] =
      idgen::generate_order_reject_ids(order_ids);
  auto reject = make_reject(
      request, std::move(venue_order_id), std::move(execution_id), reason);

  log::debug("sending - {}", reject);
  middleware::send_trading_reply(std::move(reject));
}

}  // namespace

auto execute_order(LadderBook& ladders,
                   idgen::OrderIdContext& order_ids,
                   const protocol::OrderPlacementRequest& request) -> void {
  const auto order = make_ladder_order(request);
  if (!order.has_value()) {
    reject(order_ids, request, order.error());
    return;
  }

  const auto client = identify_client(request.session);
  if (!client.has_value()) {
    reject(order_ids, request, GeneratorOrdersNotSupportedReason);
    return;
  }

  const auto execution = find_execution(ladders, *order, *client);
  if (!execution.has_value()) {
    reject(order_ids, request, describe(execution.error()));
    return;
  }

  ladders.record_execution(execution->ladder_id, *client);
  auto identity = idgen::generate_venue_order_identity(order_ids);
  send_placement_confirmation(request, identity);
  send_execution_report(request, order->quantity, execution->price, identity);
}

}  // namespace simulator::trading_system::quoting_engine
