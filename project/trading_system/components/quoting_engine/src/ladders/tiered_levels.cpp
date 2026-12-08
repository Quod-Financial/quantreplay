#include "ih/ladders/tiered_levels.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <tl/expected.hpp>

#include "core/domain/attributes.hpp"
#include "ih/ladders/execution_failure.hpp"
#include "ih/ladders/ladder.hpp"

namespace simulator::trading_system::quoting_engine {

auto facing_side(Side order_side) -> MdEntryType {
  return order_side == Side::Option::Buy ? MdEntryType::Option::Offer
                                         : MdEntryType::Option::Bid;
}

TieredLevels::TieredLevels(std::span<const PublishedLevel> tiers)
    : tiers_{tiers} {}

auto TieredLevels::facing(const Ladder& ladder, Side order_side)
    -> TieredLevels {
  // LadderBook stores each side ranked, so its levels are the tiers in order.
  return TieredLevels{facing_side(order_side) == MdEntryType::Option::Offer
                          ? ladder.asks
                          : ladder.bids};
}

auto TieredLevels::select(OrderQuantity quantity) const -> Selection {
  if (quantity <= Quantity{0.0}) {
    return tl::unexpected{ExecutionFailure::QuantityNotPositive};
  }
  if (tiers_.empty()) {
    return tl::unexpected{ExecutionFailure::NoFacingLevels};
  }

  const auto tier =
      std::ranges::find_if(tiers_, [quantity](const PublishedLevel& level) {
        return quantity <= level.quantity;
      });
  if (tier == tiers_.end()) {
    return tl::unexpected{ExecutionFailure::QuantityExceedsQuote};
  }
  return Selection{tl::in_place, tier->price};
}

auto TieredLevels::select(OrderQuantity quantity,
                          OrderPrice price,
                          std::size_t position) const -> Selection {
  if (quantity <= Quantity{0.0}) {
    return tl::unexpected{ExecutionFailure::QuantityNotPositive};
  }
  if (quantity > tiers_.back().quantity) {
    return tl::unexpected{ExecutionFailure::QuantityExceedsQuote};
  }
  const PublishedLevel& level = tiers_[position];
  if (price.primary_attribute() != level.price) {
    return tl::unexpected{ExecutionFailure::PriceMismatch};
  }

  const Quantity range_floor =
      position == 0 ? Quantity{0.0} : tiers_[position - 1].quantity;
  if (quantity <= range_floor || quantity > level.quantity) {
    return tl::unexpected{ExecutionFailure::QuantityOutsideLevelRange};
  }
  return Selection{tl::in_place, level.price};
}

}  // namespace simulator::trading_system::quoting_engine
