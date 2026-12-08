#include "ih/orders/ladder_order.hpp"

#include <fmt/format.h>

#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>

#include "common/order_field_checks.hpp"
#include "core/domain/attributes.hpp"
#include "protocol/app/order_placement_request.hpp"

namespace simulator::trading_system::quoting_engine {
namespace {

using Result = tl::expected<LadderOrder, std::string>;

struct ValidatedFields {
  Side side;
  OrderType order_type;
  OrderQuantity quantity;
};

using Validation = tl::expected<ValidatedFields, std::string>;

[[nodiscard]]
auto refuse(std::string_view violation) -> tl::unexpected<std::string> {
  return tl::unexpected{std::string{violation}};
}

[[nodiscard]]
auto is_supported(OrderType order_type) -> bool {
  return order_type == OrderType::Option::Market ||
         order_type == OrderType::Option::PreviouslyQuoted;
}

[[nodiscard]]
auto find_lifetime_violation(const protocol::OrderPlacementRequest& request)
    -> std::optional<std::string_view> {
  if (request.time_in_force.has_value()) {
    return std::make_optional(TimeInForceNotAllowedReason);
  }
  if (request.expire_time.has_value()) {
    return std::make_optional<std::string_view>("expire time is not allowed");
  }
  if (request.expire_date.has_value()) {
    return std::make_optional<std::string_view>("expire date is not allowed");
  }
  return std::nullopt;
}

[[nodiscard]]
auto validate(const protocol::OrderPlacementRequest& request) -> Validation {
  if (!request.side.has_value()) {
    return refuse(SideMissingReason);
  }
  if (!is_supported_order_side(*request.side)) {
    return refuse(SideUnsupportedReason);
  }
  if (!request.order_type.has_value()) {
    return refuse(OrderTypeMissingReason);
  }
  if (!is_supported(*request.order_type)) {
    return refuse(
        fmt::format("order type {} is not supported on a quoting listing",
                    *request.order_type));
  }
  if (!request.order_quantity.has_value()) {
    return refuse(OrderQuantityMissingReason);
  }
  if (const auto violation = find_lifetime_violation(request)) {
    return refuse(*violation);
  }
  return Validation{ValidatedFields{.side = *request.side,
                                    .order_type = *request.order_type,
                                    .quantity = *request.order_quantity}};
}

[[nodiscard]]
auto make_market_order(const protocol::OrderPlacementRequest& request,
                       Side side,
                       OrderQuantity quantity) -> Result {
  if (request.order_price.has_value()) {
    return refuse(OrderPriceNotAllowedReason);
  }
  if (request.quote_entry_id.has_value()) {
    return refuse("quote id is not allowed");
  }
  return Result{LadderOrder{
      .side = side, .quantity = quantity, .quoted_level = std::nullopt}};
}

[[nodiscard]]
auto make_previously_quoted_order(
    const protocol::OrderPlacementRequest& request,
    Side side,
    OrderQuantity quantity) -> Result {
  if (!request.order_price.has_value()) {
    return refuse(OrderPriceMissingReason);
  }
  if (!request.quote_entry_id.has_value()) {
    return refuse("quote id missing");
  }
  return Result{LadderOrder{
      .side = side,
      .quantity = quantity,
      .quoted_level = QuotedLevel{.price = *request.order_price,
                                  .level_id = *request.quote_entry_id}}};
}

}  // namespace

auto make_ladder_order(const protocol::OrderPlacementRequest& request)
    -> tl::expected<LadderOrder, std::string> {
  return validate(request).and_then([&request](const ValidatedFields& fields) {
    if (fields.order_type == OrderType::Option::Market) {
      return make_market_order(request, fields.side, fields.quantity);
    }
    return make_previously_quoted_order(request, fields.side, fields.quantity);
  });
}

}  // namespace simulator::trading_system::quoting_engine
