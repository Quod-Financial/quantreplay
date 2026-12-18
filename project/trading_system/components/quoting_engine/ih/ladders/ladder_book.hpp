#ifndef SIMULATOR_QUOTING_ENGINE_IH_LADDERS_LADDER_BOOK_HPP_
#define SIMULATOR_QUOTING_ENGINE_IH_LADDERS_LADDER_BOOK_HPP_

#include <cstddef>
#include <list>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "common/attributes.hpp"
#include "core/domain/attributes.hpp"
#include "idgen/market_entry_id.hpp"
#include "ih/ladders/ladder.hpp"
#include "quoting_engine/ladder_id_generator.hpp"

namespace simulator::trading_system::quoting_engine {

struct LevelLocation {
  const Ladder* ladder{nullptr};
  MdEntryType side{MdEntryType::Option::Bid};
  std::size_t position{0};
};

class LadderBook final {
 public:
  explicit LadderBook(std::shared_ptr<LadderIdGenerator> ladder_id_generator);

  LadderBook(const LadderBook&) = delete;
  LadderBook(LadderBook&&) noexcept = default;
  ~LadderBook() noexcept = default;

  auto operator=(const LadderBook&) -> LadderBook& = delete;
  auto operator=(LadderBook&&) noexcept -> LadderBook& = default;

  auto add(const std::vector<Level>& bids, const std::vector<Level>& asks)
      -> const Ladder&;

  [[nodiscard]]
  auto remove(const LadderId& identifier) -> bool;

  [[nodiscard]]
  auto latest() const -> const Ladder*;

  [[nodiscard]]
  auto find_level(const MarketEntryId& level_id) const
      -> std::optional<LevelLocation>;

  auto record_execution(const LadderId& ladder_id, ClientId client) -> void;

  [[nodiscard]]
  auto ladders() const -> const std::list<Ladder>& {
    return ladders_;
  }

 private:
  struct IdentifierHasher {
    auto operator()(const LadderId& identifier) const -> std::size_t;
    auto operator()(const MarketEntryId& identifier) const -> std::size_t;
  };

  using Position = std::list<Ladder>::iterator;

  template <typename Identifier, typename Location>
  using Index = std::unordered_map<Identifier, Location, IdentifierHasher>;

  [[nodiscard]]
  auto identify(const std::vector<Level>& levels)
      -> std::vector<PublishedLevel>;

  std::list<Ladder> ladders_;
  Index<LadderId, Position> ladders_by_id_;
  Index<MarketEntryId, LevelLocation> levels_by_id_;
  std::shared_ptr<LadderIdGenerator> ladder_id_generator_;
  idgen::MarketEntryIdContext entry_id_context_{
      idgen::make_market_entry_id_generation_ctx()};
};

}  // namespace simulator::trading_system::quoting_engine

#endif  // SIMULATOR_QUOTING_ENGINE_IH_LADDERS_LADDER_BOOK_HPP_
