#include <algorithm>
#include <iterator>
#include <utility>
#include <vector>

#include "ih/actions/ladder_actions.hpp"
#include "ih/ladders/ladder.hpp"
#include "ih/ladders/ladder_book.hpp"
#include "ih/ladders/ladder_validator.hpp"
#include "ih/market_data/ladder_streamer.hpp"
#include "log/logging.hpp"
#include "protocol/admin/ladder.hpp"

namespace simulator::trading_system::quoting_engine {
namespace {

[[nodiscard]]
auto to_levels(const std::vector<protocol::LadderLevel>& entries)
    -> std::vector<Level> {
  std::vector<Level> levels;
  levels.reserve(entries.size());
  std::ranges::transform(
      entries, std::back_inserter(levels), [](const auto& entry) {
        return Level{.price = entry.price, .quantity = entry.quantity};
      });
  return levels;
}

}  // namespace

auto publish_ladder(LadderBook& ladders,
                    const LadderValidator& validator,
                    const LadderStreamer& streamer,
                    const protocol::LadderPublicationRequest& request,
                    protocol::LadderPublicationReply& reply) -> void {
  if (auto violation = validator.find_violation(request)) {
    log::debug("refusing an invalid quote: {}", *violation);
    reply.result = protocol::LadderPublicationReply::Result::InvalidRequest;
    reply.error_message = std::move(*violation);
    return;
  }

  const Ladder& ladder =
      ladders.add(to_levels(request.bids), to_levels(request.asks));
  log::info("published quote `{}'", ladder.identifier);

  reply.result = protocol::LadderPublicationReply::Result::Published;
  reply.ladder_id = ladder.identifier;
  streamer.publish(ladder);
}

}  // namespace simulator::trading_system::quoting_engine
