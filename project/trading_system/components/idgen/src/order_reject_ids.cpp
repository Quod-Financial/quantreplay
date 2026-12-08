#include "idgen/order_reject_ids.hpp"

#include <utility>

#include "idgen/venue_order_identity.hpp"

namespace simulator::trading_system::idgen {

auto generate_order_reject_ids(OrderIdContext& ctx) -> OrderRejectIds {
  auto identity = generate_venue_order_identity(ctx);
  auto execution_id = generate_execution_id(identity);
  return OrderRejectIds{.venue_order_id = identity.venue_order_id(),
                        .execution_id = std::move(execution_id)};
}

}  // namespace simulator::trading_system::idgen
