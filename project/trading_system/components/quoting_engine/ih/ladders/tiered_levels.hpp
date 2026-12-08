#ifndef SIMULATOR_QUOTING_ENGINE_IH_LADDERS_TIERED_LEVELS_HPP_
#define SIMULATOR_QUOTING_ENGINE_IH_LADDERS_TIERED_LEVELS_HPP_

#include <cstddef>
#include <span>
#include <tl/expected.hpp>

#include "core/domain/attributes.hpp"
#include "ih/ladders/execution_failure.hpp"
#include "ih/ladders/ladder.hpp"

namespace simulator::trading_system::quoting_engine {

[[nodiscard]]
auto facing_side(Side order_side) -> MdEntryType;

class TieredLevels final {
 public:
  using Selection = tl::expected<ExecutionPrice, ExecutionFailure>;

  [[nodiscard]]
  static auto facing(const Ladder& ladder, Side order_side) -> TieredLevels;

  [[nodiscard]]
  auto select(OrderQuantity quantity) const -> Selection;

  [[nodiscard]]
  auto select(OrderQuantity quantity,
              OrderPrice price,
              std::size_t position) const -> Selection;

 private:
  explicit TieredLevels(std::span<const PublishedLevel> tiers);

  std::span<const PublishedLevel> tiers_;
};

}  // namespace simulator::trading_system::quoting_engine

#endif  // SIMULATOR_QUOTING_ENGINE_IH_LADDERS_TIERED_LEVELS_HPP_
