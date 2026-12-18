#ifndef SIMULATOR_MATCHING_ENGINE_IH_MARKET_DATA_TOOLS_ALGORITHMS_HPP_
#define SIMULATOR_MATCHING_ENGINE_IH_MARKET_DATA_TOOLS_ALGORITHMS_HPP_

#include <algorithm>
#include <optional>

#include "core/common/unreachable.hpp"
#include "core/domain/attributes.hpp"

namespace simulator::trading_system::matching_engine::mdata {

[[nodiscard]]
constexpr auto is_empty_quantity(const Quantity& quantity) -> bool {
  return quantity <= Quantity{0};
}

[[nodiscard]]
constexpr auto contains(const auto& collection, const MdEntryType type)
    -> bool {
  return std::ranges::find(collection, type) != std::end(collection);
}

[[nodiscard]]
constexpr auto contains(const auto& collection, const MdEntryType::Option type)
    -> bool {
  return contains(collection, static_cast<MdEntryType>(type));
}

[[nodiscard]]
constexpr auto contains(const auto& collection,
                        const std::optional<MdEntryType> type) -> bool {
  return type.has_value() ? contains(collection, *type) : false;
}

[[nodiscard]]
constexpr auto contains(const std::optional<auto>& collection,
                        const MdEntryType::Option type) -> bool {
  return collection.has_value() ? contains(*collection, type) : false;
}

[[nodiscard]]
constexpr auto to_entry_type(const Side side, const OrderType order_type)
    -> MdEntryType {
  const bool is_buy = side == Side::Option::Buy;
  switch (static_cast<OrderType::Option>(order_type)) {
    case OrderType::Option::Limit:
      return is_buy ? MdEntryType::Option::Bid : MdEntryType::Option::Offer;
    case OrderType::Option::Market:
      return is_buy ? MdEntryType::Option::MarketBid
                    : MdEntryType::Option::MarketOffer;
    case OrderType::Option::PreviouslyQuoted:
      break;
  }
  core::unreachable();
}

}  // namespace simulator::trading_system::matching_engine::mdata

#endif  // SIMULATOR_MATCHING_ENGINE_IH_MARKET_DATA_TOOLS_ALGORITHMS_HPP_
