#include "ih/orders/execution_lookup.hpp"

#include <tl/expected.hpp>

#include "common/attributes.hpp"
#include "core/domain/attributes.hpp"
#include "ih/ladders/execution_failure.hpp"
#include "ih/ladders/ladder.hpp"
#include "ih/ladders/ladder_book.hpp"
#include "ih/ladders/tiered_levels.hpp"

namespace simulator::trading_system::quoting_engine {

auto find_market_execution(const LadderBook& ladders,
                           const ClientId& client,
                           Side side,
                           OrderQuantity quantity) -> ExecutionLookup {
  const Ladder* const ladder = ladders.latest();
  if (ladder == nullptr) {
    return tl::unexpected{ExecutionFailure::NoExecutableQuote};
  }
  if (ladder->executors.contains(client)) {
    return tl::unexpected{ExecutionFailure::QuoteAlreadyExecuted};
  }
  return TieredLevels::facing(*ladder, side)
      .select(quantity)
      .map([ladder](ExecutionPrice level_price) {
        return LadderExecution{.ladder_id = ladder->identifier,
                               .price = level_price};
      });
}

auto find_previously_quoted_execution(const LadderBook& ladders,
                                      const ClientId& client,
                                      Side side,
                                      OrderQuantity quantity,
                                      OrderPrice price,
                                      const MarketEntryId& level_id)
    -> ExecutionLookup {
  const auto location = ladders.find_level(level_id);
  if (!location.has_value() || location->side != facing_side(side)) {
    return tl::unexpected{ExecutionFailure::QuoteNotFound};
  }
  const Ladder& ladder = *location->ladder;
  if (ladder.executors.contains(client)) {
    return tl::unexpected{ExecutionFailure::QuoteAlreadyExecuted};
  }
  return TieredLevels::facing(ladder, side)
      .select(quantity, price, location->position)
      .map([&ladder](ExecutionPrice level_price) {
        return LadderExecution{.ladder_id = ladder.identifier,
                               .price = level_price};
      });
}

}  // namespace simulator::trading_system::quoting_engine
