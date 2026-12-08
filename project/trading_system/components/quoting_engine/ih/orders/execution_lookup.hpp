#ifndef SIMULATOR_QUOTING_ENGINE_IH_ORDERS_EXECUTION_LOOKUP_HPP_
#define SIMULATOR_QUOTING_ENGINE_IH_ORDERS_EXECUTION_LOOKUP_HPP_

#include <tl/expected.hpp>

#include "common/attributes.hpp"
#include "core/domain/attributes.hpp"
#include "ih/ladders/execution_failure.hpp"
#include "ih/ladders/ladder_book.hpp"

namespace simulator::trading_system::quoting_engine {

struct LadderExecution {
  LadderId ladder_id;
  ExecutionPrice price;
};

using ExecutionLookup = tl::expected<LadderExecution, ExecutionFailure>;

[[nodiscard]]
auto find_market_execution(const LadderBook& ladders,
                           const ClientId& client,
                           Side side,
                           OrderQuantity quantity) -> ExecutionLookup;

[[nodiscard]]
auto find_previously_quoted_execution(const LadderBook& ladders,
                                      const ClientId& client,
                                      Side side,
                                      OrderQuantity quantity,
                                      OrderPrice price,
                                      const MarketEntryId& level_id)
    -> ExecutionLookup;

}  // namespace simulator::trading_system::quoting_engine

#endif  // SIMULATOR_QUOTING_ENGINE_IH_ORDERS_EXECUTION_LOOKUP_HPP_
