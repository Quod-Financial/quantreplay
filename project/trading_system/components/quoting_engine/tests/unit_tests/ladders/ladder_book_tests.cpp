#include <gmock/gmock.h>

#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "common/attributes.hpp"
#include "core/domain/attributes.hpp"
#include "core/tools/time.hpp"
#include "ih/ladders/ladder.hpp"
#include "ih/ladders/ladder_book.hpp"
#include "quoting_engine/ladder_id_generator.hpp"

namespace simulator::trading_system::quoting_engine::test {
namespace {

using namespace ::testing;  // NOLINT

// NOLINTBEGIN(*magic-numbers*)

struct QuotingEngineLadderBook : public Test {
  [[nodiscard]]
  static auto level(double quantity, double price) -> Level {
    return Level{.price = Price{price}, .quantity = Quantity{quantity}};
  }

  [[nodiscard]]
  static auto IsLevel(double quantity, double price) {
    return AllOf(Field(&PublishedLevel::quantity, Eq(Quantity{quantity})),
                 Field(&PublishedLevel::price, Eq(Price{price})));
  }

  [[nodiscard]]
  static auto IsLocationOf(const Ladder& ladder,
                           MdEntryType::Option side,
                           std::size_t position) {
    return Optional(
        AllOf(Field(&LevelLocation::ladder, Eq(std::addressof(ladder))),
              Field(&LevelLocation::side, Eq(side)),
              Field(&LevelLocation::position, Eq(position))));
  }

  [[nodiscard]]
  static auto counter_of(const PublishedLevel& level) -> std::uint64_t {
    const std::string& entry_id = level.entry_id.value();
    return std::stoull(entry_id.substr(entry_id.find(':') + 1));
  }

  auto add_ladder(double bid_price) -> const Ladder& {
    return book.add(
        {Level{.price = Price{bid_price}, .quantity = Quantity{100}}}, {});
  }

  LadderBook book{std::make_shared<LadderIdGenerator>()};
};

TEST_F(QuotingEngineLadderBook, KeepsEarlierLaddersActive) {
  add_ladder(1.25);
  add_ladder(1.5);

  ASSERT_THAT(book.ladders(), SizeIs(2));
}

TEST_F(QuotingEngineLadderBook, KeepsLaddersInPublicationOrder) {
  const LadderId first_id = add_ladder(1.25).identifier;
  const LadderId second_id = add_ladder(1.5).identifier;

  ASSERT_THAT(book.ladders(),
              ElementsAre(Field(&Ladder::identifier, Eq(first_id)),
                          Field(&Ladder::identifier, Eq(second_id))));
}

TEST_F(QuotingEngineLadderBook, KeepsAddedLadderInPlaceOnLaterPublications) {
  const Ladder& first = add_ladder(1.25);
  add_ladder(1.5);
  add_ladder(1.75);

  ASSERT_THAT(std::addressof(book.ladders().front()),
              Eq(std::addressof(first)));
}

TEST_F(QuotingEngineLadderBook, StampsLadderWithPublicationTime) {
  const auto before = core::get_current_system_time();
  const auto publication_time = add_ladder(1.25).publication_time;
  const auto after = core::get_current_system_time();

  ASSERT_THAT(publication_time, AllOf(Ge(before), Le(after)));
}

TEST_F(QuotingEngineLadderBook, AssignsDistinctEntryIdToEveryLevel) {
  const auto level = [](double price) {
    return Level{.price = Price{price}, .quantity = Quantity{100}};
  };

  const Ladder& ladder = book.add({level(1.25), level(1.25)}, {level(1.5)});

  ASSERT_THAT(ladder.bids, SizeIs(2));
  ASSERT_THAT(ladder.asks, SizeIs(1));
  EXPECT_NE(ladder.bids[0].entry_id, ladder.bids[1].entry_id);
  EXPECT_NE(ladder.bids[1].entry_id, ladder.asks[0].entry_id);
  EXPECT_NE(ladder.asks[0].entry_id, ladder.bids[0].entry_id);
}

TEST_F(QuotingEngineLadderBook, StoresBidsByAscendingQuantity) {
  const Ladder& ladder =
      book.add({level(10, 9), level(15, 5), level(5, 8)}, {});

  ASSERT_THAT(ladder.bids,
              ElementsAre(IsLevel(5, 8), IsLevel(10, 9), IsLevel(15, 5)));
}

TEST_F(QuotingEngineLadderBook, StoresAsksByAscendingQuantity) {
  const Ladder& ladder =
      book.add({}, {level(10, 8), level(15, 11), level(5, 9)});

  ASSERT_THAT(ladder.asks,
              ElementsAre(IsLevel(5, 9), IsLevel(10, 8), IsLevel(15, 11)));
}

TEST_F(QuotingEngineLadderBook, StoresHighestOfBidsWithEqualQuantityFirst) {
  const Ladder& ladder = book.add({level(5, 8), level(5, 9)}, {});

  ASSERT_THAT(ladder.bids, ElementsAre(IsLevel(5, 9), IsLevel(5, 8)));
}

TEST_F(QuotingEngineLadderBook, StoresLowestOfAsksWithEqualQuantityFirst) {
  const Ladder& ladder = book.add({}, {level(5, 9), level(5, 8)});

  ASSERT_THAT(ladder.asks, ElementsAre(IsLevel(5, 8), IsLevel(5, 9)));
}

TEST_F(QuotingEngineLadderBook, AssignsEntryIdsToBidsInRankedOrder) {
  const Ladder& ladder = book.add({level(10, 8), level(5, 9)}, {});

  ASSERT_THAT(ladder.bids, ElementsAre(IsLevel(5, 9), IsLevel(10, 8)));
  ASSERT_LT(counter_of(ladder.bids[0]), counter_of(ladder.bids[1]));
}

TEST_F(QuotingEngineLadderBook, AssignsEntryIdsToAsksInRankedOrder) {
  const Ladder& ladder = book.add({}, {level(10, 8), level(5, 9)});

  ASSERT_THAT(ladder.asks, ElementsAre(IsLevel(5, 9), IsLevel(10, 8)));
  ASSERT_LT(counter_of(ladder.asks[0]), counter_of(ladder.asks[1]));
}

TEST_F(QuotingEngineLadderBook, HasNoLatestLadderBeforeFirstPublication) {
  ASSERT_THAT(book.latest(), IsNull());
}

TEST_F(QuotingEngineLadderBook, ReportsMostRecentlyPublishedLadderAsLatest) {
  add_ladder(1.25);
  add_ladder(1.5);

  ASSERT_THAT(book.latest(),
              Pointee(ResultOf(
                  [](const Ladder& ladder) { return ladder.bids; },
                  ElementsAre(Field(&PublishedLevel::price, Eq(Price{1.5}))))));
}

TEST_F(QuotingEngineLadderBook,
       ReportsPreviousActiveLadderAsLatestAfterLatestLadderIsRemoved) {
  const LadderId first_id = add_ladder(1.25).identifier;
  const LadderId second_id = add_ladder(1.5).identifier;

  std::ignore = book.remove(second_id);

  ASSERT_THAT(book.latest(), Pointee(Field(&Ladder::identifier, Eq(first_id))));
}

TEST_F(QuotingEngineLadderBook, KeepsLatestLadderWhenEarlierLadderIsRemoved) {
  const LadderId first_id = add_ladder(1.25).identifier;
  const LadderId second_id = add_ladder(1.5).identifier;

  std::ignore = book.remove(first_id);

  ASSERT_THAT(book.latest(),
              Pointee(Field(&Ladder::identifier, Eq(second_id))));
}

TEST_F(QuotingEngineLadderBook, HasNoLatestLadderAfterOnlyLadderIsRemoved) {
  const LadderId ladder_id = add_ladder(1.25).identifier;

  std::ignore = book.remove(ladder_id);

  ASSERT_THAT(book.latest(), IsNull());
}

TEST_F(QuotingEngineLadderBook, RefusesRemovalOfUnknownLadder) {
  add_ladder(1.25);

  ASSERT_FALSE(book.remove(LadderId{"unknown"}));
}

TEST_F(QuotingEngineLadderBook, RefusesRemovalOfAlreadyRemovedLadder) {
  const LadderId ladder_id = add_ladder(1.25).identifier;
  std::ignore = book.remove(ladder_id);

  ASSERT_FALSE(book.remove(ladder_id));
}

TEST_F(QuotingEngineLadderBook, ReportsRemovalOfActiveLadder) {
  const LadderId ladder_id = add_ladder(1.25).identifier;

  ASSERT_TRUE(book.remove(ladder_id));
}

TEST_F(QuotingEngineLadderBook, KeepsActiveLaddersOnRemovalOfUnknownLadder) {
  const LadderId first_id = add_ladder(1.25).identifier;
  const LadderId second_id = add_ladder(1.5).identifier;

  std::ignore = book.remove(LadderId{"unknown"});

  ASSERT_THAT(book.ladders(),
              ElementsAre(Field(&Ladder::identifier, Eq(first_id)),
                          Field(&Ladder::identifier, Eq(second_id))));
}

TEST_F(QuotingEngineLadderBook, RemovesOnlyRemovedLadder) {
  const LadderId first_id = add_ladder(1.25).identifier;
  const LadderId removed_id = add_ladder(1.5).identifier;
  const LadderId third_id = add_ladder(1.75).identifier;

  std::ignore = book.remove(removed_id);

  ASSERT_THAT(book.ladders(),
              ElementsAre(Field(&Ladder::identifier, Eq(first_id)),
                          Field(&Ladder::identifier, Eq(third_id))));
}

TEST_F(QuotingEngineLadderBook, RecordsExecutionOnlyOnExecutedLadder) {
  add_ladder(1.25);
  const LadderId executed_id = add_ladder(1.5).identifier;
  add_ladder(1.75);

  book.record_execution(executed_id, ClientId{"CLIENT"});

  ASSERT_THAT(
      book.ladders(),
      ElementsAre(Field(&Ladder::executors, IsEmpty()),
                  Field(&Ladder::executors, ElementsAre(ClientId{"CLIENT"})),
                  Field(&Ladder::executors, IsEmpty())));
}

TEST_F(QuotingEngineLadderBook, FindsNoLevelWithUnknownId) {
  add_ladder(1.25);

  ASSERT_THAT(book.find_level(MarketEntryId{"unknown"}), Eq(std::nullopt));
}

TEST_F(QuotingEngineLadderBook, FindsNoLevelOfRemovedLadder) {
  const Ladder& removed = add_ladder(1.25);
  const LadderId removed_id = removed.identifier;
  const MarketEntryId level_id = removed.bids.front().entry_id;

  std::ignore = book.remove(removed_id);

  ASSERT_THAT(book.find_level(level_id), Eq(std::nullopt));
}

TEST_F(QuotingEngineLadderBook, FindsBidLevelInItsLadder) {
  add_ladder(1.25);
  const Ladder& ladder = book.add({level(5, 8), level(10, 7)}, {level(5, 9)});
  add_ladder(1.5);

  ASSERT_THAT(book.find_level(ladder.bids.back().entry_id),
              IsLocationOf(ladder, MdEntryType::Option::Bid, 1));
}

TEST_F(QuotingEngineLadderBook, FindsAskLevelInItsLadder) {
  add_ladder(1.25);
  const Ladder& ladder = book.add({level(5, 8)}, {level(5, 9), level(10, 11)});
  add_ladder(1.5);

  ASSERT_THAT(book.find_level(ladder.asks.back().entry_id),
              IsLocationOf(ladder, MdEntryType::Option::Offer, 1));
}

TEST_F(QuotingEngineLadderBook,
       FindsLevelOfKeptLadderAfterOtherLadderIsRemoved) {
  const LadderId removed_id = add_ladder(1.25).identifier;
  const Ladder& kept = add_ladder(1.5);

  std::ignore = book.remove(removed_id);

  ASSERT_THAT(book.find_level(kept.bids.front().entry_id),
              IsLocationOf(kept, MdEntryType::Option::Bid, 0));
}

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::trading_system::quoting_engine::test
