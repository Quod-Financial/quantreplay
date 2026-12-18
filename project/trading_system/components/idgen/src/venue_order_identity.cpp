#include "idgen/venue_order_identity.hpp"

#include <fmt/format.h>

#include <stdexcept>
#include <utility>

#include "common/attributes.hpp"
#include "core/domain/attributes.hpp"
#include "idgen/execution_id.hpp"
#include "idgen/order_id.hpp"

namespace simulator::trading_system::idgen {

VenueOrderIdentity::VenueOrderIdentity(
    VenueOrderId venue_order_id,
    ExecutionIdContext execution_id_context) noexcept
    : venue_order_id_{std::move(venue_order_id)},
      execution_id_context_{std::move(execution_id_context)} {}

auto generate_venue_order_identity(OrderIdContext& ctx) -> VenueOrderIdentity {
  const OrderId order_id = generate_new_id(ctx);
  return VenueOrderIdentity{VenueOrderId{fmt::to_string(order_id)},
                            make_execution_id_generation_ctx(order_id)};
}

auto generate_execution_id(VenueOrderIdentity& identity) -> ExecutionId {
  auto execution_id = generate_new_id(identity.execution_id_context_);
  if (!execution_id.has_value()) {
    throw std::runtime_error{"failed to generate an execution identifier"};
  }
  return *std::move(execution_id);
}

}  // namespace simulator::trading_system::idgen
