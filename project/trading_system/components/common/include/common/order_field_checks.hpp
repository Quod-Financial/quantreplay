#ifndef SIMULATOR_TRADING_SYSTEM_COMPONENTS_COMMON_ORDER_FIELD_CHECKS_HPP_
#define SIMULATOR_TRADING_SYSTEM_COMPONENTS_COMMON_ORDER_FIELD_CHECKS_HPP_

#include <string_view>

#include "core/domain/attributes.hpp"

namespace simulator::trading_system {

constexpr std::string_view SideMissingReason{"side missing"};
constexpr std::string_view SideUnsupportedReason{"unsupported side value"};
constexpr std::string_view OrderTypeMissingReason{"order type missing"};
constexpr std::string_view OrderQuantityMissingReason{"order quantity missing"};
constexpr std::string_view OrderPriceMissingReason{"order price missing"};
constexpr std::string_view OrderPriceNotAllowedReason{
    "order price is not allowed"};
constexpr std::string_view TimeInForceNotAllowedReason{
    "time in force is not allowed"};

[[nodiscard]]
auto is_supported_order_side(Side side) -> bool;

}  // namespace simulator::trading_system

#endif  // SIMULATOR_TRADING_SYSTEM_COMPONENTS_COMMON_ORDER_FIELD_CHECKS_HPP_
