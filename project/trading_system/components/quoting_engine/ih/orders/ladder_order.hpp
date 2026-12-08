#ifndef SIMULATOR_QUOTING_ENGINE_IH_ORDERS_LADDER_ORDER_HPP_
#define SIMULATOR_QUOTING_ENGINE_IH_ORDERS_LADDER_ORDER_HPP_

#include <optional>
#include <string>
#include <tl/expected.hpp>

#include "core/domain/attributes.hpp"
#include "protocol/app/order_placement_request.hpp"

namespace simulator::trading_system::quoting_engine {

struct QuotedLevel {
  OrderPrice price;
  MarketEntryId level_id;
};

struct LadderOrder {
  Side side{Side::Option::Buy};
  OrderQuantity quantity{0.};
  std::optional<QuotedLevel> quoted_level;
};

[[nodiscard]]
auto make_ladder_order(const protocol::OrderPlacementRequest& request)
    -> tl::expected<LadderOrder, std::string>;

}  // namespace simulator::trading_system::quoting_engine

#endif  // SIMULATOR_QUOTING_ENGINE_IH_ORDERS_LADDER_ORDER_HPP_
