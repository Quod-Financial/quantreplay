#ifndef SIMULATOR_QUOTING_ENGINE_IH_LADDERS_EXECUTION_FAILURE_HPP_
#define SIMULATOR_QUOTING_ENGINE_IH_LADDERS_EXECUTION_FAILURE_HPP_

#include <cstdint>

namespace simulator::trading_system::quoting_engine {

enum class ExecutionFailure : std::uint8_t {
  NoExecutableQuote,
  QuoteNotFound,
  QuoteAlreadyExecuted,
  QuantityNotPositive,
  NoFacingLevels,
  QuantityExceedsQuote,
  PriceMismatch,
  QuantityOutsideLevelRange
};

}  // namespace simulator::trading_system::quoting_engine

#endif  // SIMULATOR_QUOTING_ENGINE_IH_LADDERS_EXECUTION_FAILURE_HPP_
