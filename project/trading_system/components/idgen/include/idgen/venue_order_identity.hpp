#ifndef SIMULATOR_TRADING_SYSTEM_COMPONENTS_IDGEN_VENUE_ORDER_IDENTITY_HPP_
#define SIMULATOR_TRADING_SYSTEM_COMPONENTS_IDGEN_VENUE_ORDER_IDENTITY_HPP_

#include "core/domain/attributes.hpp"
#include "idgen/execution_id.hpp"
#include "idgen/order_id.hpp"

namespace simulator::trading_system::idgen {

class VenueOrderIdentity;

[[nodiscard]]
auto generate_venue_order_identity(OrderIdContext& ctx) -> VenueOrderIdentity;

// Throws std::runtime_error once the order's execution identifiers run out.
[[nodiscard]]
auto generate_execution_id(VenueOrderIdentity& identity) -> ExecutionId;

class VenueOrderIdentity final {
 public:
  [[nodiscard]]
  auto venue_order_id() const noexcept -> const VenueOrderId& {
    return venue_order_id_;
  }

 private:
  VenueOrderIdentity(VenueOrderId venue_order_id,
                     ExecutionIdContext execution_id_context) noexcept;

  friend auto generate_venue_order_identity(OrderIdContext& ctx)
      -> VenueOrderIdentity;
  friend auto generate_execution_id(VenueOrderIdentity& identity)
      -> ExecutionId;

  VenueOrderId venue_order_id_;
  ExecutionIdContext execution_id_context_;
};

}  // namespace simulator::trading_system::idgen

#endif  // SIMULATOR_TRADING_SYSTEM_COMPONENTS_IDGEN_VENUE_ORDER_IDENTITY_HPP_
