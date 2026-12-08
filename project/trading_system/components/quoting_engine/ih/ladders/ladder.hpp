#ifndef SIMULATOR_QUOTING_ENGINE_IH_LADDERS_LADDER_HPP_
#define SIMULATOR_QUOTING_ENGINE_IH_LADDERS_LADDER_HPP_

#include <set>
#include <vector>

#include "common/attributes.hpp"
#include "core/domain/attributes.hpp"
#include "core/tools/time.hpp"

namespace simulator::trading_system::quoting_engine {

struct Level {
  Price price;
  Quantity quantity;

  [[nodiscard]]
  auto operator==(const Level&) const -> bool = default;
};

struct PublishedLevel {
  MarketEntryId entry_id;
  Price price;
  Quantity quantity;
};

struct Ladder {
  LadderId identifier;
  core::sys_us publication_time;
  std::vector<PublishedLevel> bids;
  std::vector<PublishedLevel> asks;
  std::set<ClientId> executors;
};

}  // namespace simulator::trading_system::quoting_engine

#endif  // SIMULATOR_QUOTING_ENGINE_IH_LADDERS_LADDER_HPP_
