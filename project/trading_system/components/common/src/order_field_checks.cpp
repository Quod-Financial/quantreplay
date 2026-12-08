#include "common/order_field_checks.hpp"

#include "core/domain/attributes.hpp"

namespace simulator::trading_system {

auto is_supported_order_side(Side side) -> bool {
  return side == Side::Option::Buy || side == Side::Option::Sell ||
         side == Side::Option::SellShort ||
         side == Side::Option::SellShortExempt;
}

}  // namespace simulator::trading_system
