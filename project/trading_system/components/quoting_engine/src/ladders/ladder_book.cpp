#include "ih/ladders/ladder_book.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "common/attributes.hpp"
#include "core/domain/attributes.hpp"
#include "core/tools/time.hpp"
#include "idgen/market_entry_id.hpp"
#include "ih/ladders/ladder.hpp"

namespace simulator::trading_system::quoting_engine {
namespace {

template <typename BetterPrice>
[[nodiscard]]
auto rank(std::vector<Level> levels, BetterPrice better_price)
    -> std::vector<Level> {
  std::ranges::stable_sort(
      levels, [better_price](const Level& left, const Level& right) {
        if (left.quantity != right.quantity) {
          return left.quantity < right.quantity;
        }
        return better_price(left.price, right.price);
      });
  return levels;
}

}  // namespace

LadderBook::LadderBook(std::shared_ptr<LadderIdGenerator> ladder_id_generator)
    : ladder_id_generator_{std::move(ladder_id_generator)} {
  if (ladder_id_generator_ == nullptr) {
    throw std::invalid_argument{"ladder id generator cannot be null"};
  }
}

auto LadderBook::IdentifierHasher::operator()(const LadderId& identifier) const
    -> std::size_t {
  return std::hash<std::string>{}(identifier.value());
}

auto LadderBook::IdentifierHasher::operator()(
    const MarketEntryId& identifier) const -> std::size_t {
  return std::hash<std::string>{}(identifier.value());
}

auto LadderBook::add(const std::vector<Level>& bids,
                     const std::vector<Level>& asks) -> const Ladder& {
  const auto ladder = ladders_.insert(
      ladders_.end(),
      Ladder{.identifier = ladder_id_generator_->generate(),
             .publication_time = core::get_current_system_time(),
             .bids = identify(rank(bids, std::greater<>{})),
             .asks = identify(rank(asks, std::less<>{})),
             .executors = {}});
  ladders_by_id_.emplace(ladder->identifier, ladder);
  for (std::size_t position = 0; position < ladder->bids.size(); ++position) {
    levels_by_id_.emplace(ladder->bids[position].entry_id,
                          LevelLocation{.ladder = std::addressof(*ladder),
                                        .side = MdEntryType::Option::Bid,
                                        .position = position});
  }
  for (std::size_t position = 0; position < ladder->asks.size(); ++position) {
    levels_by_id_.emplace(ladder->asks[position].entry_id,
                          LevelLocation{.ladder = std::addressof(*ladder),
                                        .side = MdEntryType::Option::Offer,
                                        .position = position});
  }
  return *ladder;
}

auto LadderBook::identify(const std::vector<Level>& levels)
    -> std::vector<PublishedLevel> {
  std::vector<PublishedLevel> published;
  published.reserve(levels.size());
  std::ranges::transform(
      levels, std::back_inserter(published), [this](const Level& level) {
        return PublishedLevel{
            .entry_id = idgen::generate_new_id(entry_id_context_),
            .price = level.price,
            .quantity = level.quantity};
      });
  return published;
}

auto LadderBook::remove(const LadderId& identifier) -> bool {
  const auto indexed = ladders_by_id_.find(identifier);
  if (indexed == ladders_by_id_.end()) {
    return false;
  }
  const auto ladder = indexed->second;
  for (const PublishedLevel& level : ladder->bids) {
    levels_by_id_.erase(level.entry_id);
  }
  for (const PublishedLevel& level : ladder->asks) {
    levels_by_id_.erase(level.entry_id);
  }
  ladders_by_id_.erase(indexed);
  ladders_.erase(ladder);
  return true;
}

auto LadderBook::latest() const -> const Ladder* {
  return ladders_.empty() ? nullptr : &ladders_.back();
}

auto LadderBook::find_level(const MarketEntryId& level_id) const
    -> std::optional<LevelLocation> {
  const auto indexed = levels_by_id_.find(level_id);
  if (indexed == levels_by_id_.end()) {
    return std::nullopt;
  }
  return std::make_optional(indexed->second);
}

auto LadderBook::record_execution(const LadderId& ladder_id, ClientId client)
    -> void {
  const auto indexed = ladders_by_id_.find(ladder_id);
  if (indexed != ladders_by_id_.end()) {
    indexed->second->executors.insert(std::move(client));
  }
}

}  // namespace simulator::trading_system::quoting_engine
