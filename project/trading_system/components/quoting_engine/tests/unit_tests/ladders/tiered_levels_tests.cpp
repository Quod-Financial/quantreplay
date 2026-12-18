#include <gmock/gmock.h>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/domain/attributes.hpp"
#include "core/tools/time.hpp"
#include "ih/ladders/execution_failure.hpp"
#include "ih/ladders/ladder.hpp"
#include "ih/ladders/ladder_book.hpp"
#include "ih/ladders/tiered_levels.hpp"
#include "quoting_engine/ladder_id_generator.hpp"
#include "test_utils/matchers.hpp"

namespace simulator::trading_system::quoting_engine::test {
namespace {

using namespace ::testing;  // NOLINT

// NOLINTBEGIN(*magic-numbers*)

// NOLINTBEGIN(modernize-use-trailing-return-type,cppcoreguidelines-avoid-const-or-ref-data-members)
MATCHER_P(SelectsPrice,
          price,
          "selects price " + ::testing::PrintToString(price)) {
  if (!arg.has_value()) {
    *result_listener << "which failed with execution failure "
                     << ::testing::PrintToString(arg.error());
    return false;
  }
  *result_listener << "which selected price " << arg->value();
  return *arg == ExecutionPrice{static_cast<double>(price)};
}
// NOLINTEND(modernize-use-trailing-return-type,cppcoreguidelines-avoid-const-or-ref-data-members)

[[nodiscard]]
auto level(std::string entry_id, double quantity, double price)
    -> PublishedLevel {
  return PublishedLevel{.entry_id = MarketEntryId{std::move(entry_id)},
                        .price = Price{price},
                        .quantity = Quantity{quantity}};
}

[[nodiscard]]
auto make_ladder(std::vector<PublishedLevel> bids,
                 std::vector<PublishedLevel> asks) -> Ladder {
  return Ladder{.identifier = LadderId{"quote"},
                .publication_time = core::sys_us{},
                .bids = std::move(bids),
                .asks = std::move(asks),
                .executors = {}};
}

[[nodiscard]]
auto ladder_with_asks(std::vector<PublishedLevel> asks) -> Ladder {
  return make_ladder({}, std::move(asks));
}

[[nodiscard]]
auto ladder_with_bids(std::vector<PublishedLevel> bids) -> Ladder {
  return make_ladder(std::move(bids), {});
}

[[nodiscard]]
auto request_level(double quantity, double price) -> Level {
  return Level{.price = Price{price}, .quantity = Quantity{quantity}};
}

[[nodiscard]]
auto publish(const std::vector<Level>& bids, const std::vector<Level>& asks)
    -> Ladder {
  LadderBook book{std::make_shared<LadderIdGenerator>()};
  return book.add(bids, asks);
}

[[nodiscard]]
auto entry_id_priced(const std::vector<PublishedLevel>& levels, double price)
    -> std::string {
  const auto level =
      std::ranges::find(levels, Price{price}, &PublishedLevel::price);
  return level == levels.end() ? std::string{} : level->entry_id.value();
}

[[nodiscard]]
auto market(const Ladder& ladder, Side side, double quantity)
    -> TieredLevels::Selection {
  return TieredLevels::facing(ladder, side).select(OrderQuantity{quantity});
}

[[nodiscard]]
auto buy_quoted(const Ladder& ladder,
                double quantity,
                double price,
                const std::string& level_id) -> TieredLevels::Selection {
  return TieredLevels::facing(ladder, Side::Option::Buy)
      .select(OrderQuantity{quantity},
              OrderPrice{price},
              static_cast<std::size_t>(std::ranges::distance(
                  ladder.asks.begin(),
                  std::ranges::find(ladder.asks,
                                    MarketEntryId{level_id},
                                    &PublishedLevel::entry_id))));
}

[[nodiscard]]
auto tiered_asks() -> Ladder {
  return ladder_with_asks(
      {level("ask-5", 5, 8), level("ask-10", 10, 9), level("ask-15", 15, 11)});
}

[[nodiscard]]
auto tiered_bids() -> Ladder {
  return ladder_with_bids(
      {level("bid-5", 5, 8), level("bid-10", 10, 7), level("bid-15", 15, 5)});
}

TEST(QuotingEngineFacingSide, TakesOffersAsSideFacingBuyOrder) {
  ASSERT_THAT(facing_side(Side::Option::Buy), Eq(MdEntryType::Option::Offer));
}

struct QuotingEngineFacingSideSellSides : public TestWithParam<Side::Option> {};

TEST_P(QuotingEngineFacingSideSellSides, TakesBidsAsSideFacingSellOrder) {
  ASSERT_THAT(facing_side(GetParam()), Eq(MdEntryType::Option::Bid));
}

INSTANTIATE_TEST_SUITE_P(QuotingEngine,
                         QuotingEngineFacingSideSellSides,
                         Values(Side::Option::Sell,
                                Side::Option::SellShort,
                                Side::Option::SellShortExempt));

struct QuotingEngineTieredLevelsMarketAsks
    : public TestWithParam<std::pair<double, double>> {};

TEST_P(QuotingEngineTieredLevelsMarketAsks,
       ExecutesBuyOrderAtAskWhoseRangeHoldsQuantity) {
  const auto [quantity, price] = GetParam();

  ASSERT_THAT(market(tiered_asks(), Side::Option::Buy, quantity),
              SelectsPrice(price));
}

INSTANTIATE_TEST_SUITE_P(QuotingEngine,
                         QuotingEngineTieredLevelsMarketAsks,
                         Values(std::make_pair(3, 8),
                                std::make_pair(5, 8),
                                std::make_pair(7, 9),
                                std::make_pair(10, 9),
                                std::make_pair(15, 11)));

struct QuotingEngineTieredLevelsMarketBids
    : public TestWithParam<std::pair<double, double>> {};

TEST_P(QuotingEngineTieredLevelsMarketBids,
       ExecutesSellOrderAtBidWhoseRangeHoldsQuantity) {
  const auto [quantity, price] = GetParam();

  ASSERT_THAT(market(tiered_bids(), Side::Option::Sell, quantity),
              SelectsPrice(price));
}

INSTANTIATE_TEST_SUITE_P(QuotingEngine,
                         QuotingEngineTieredLevelsMarketBids,
                         Values(std::make_pair(3, 8),
                                std::make_pair(5, 8),
                                std::make_pair(7, 7),
                                std::make_pair(10, 7),
                                std::make_pair(15, 5)));

TEST(QuotingEngineTieredLevels, RejectsMarketOrderForZeroQuantity) {
  ASSERT_THAT(market(tiered_asks(), Side::Option::Buy, 0),
              FailsWith(ExecutionFailure::QuantityNotPositive));
}

TEST(QuotingEngineTieredLevels, RejectsMarketOrderWhenFacingSideHasNoLevels) {
  const Ladder bids_only = ladder_with_bids({level("bid", 5, 8)});

  ASSERT_THAT(market(bids_only, Side::Option::Buy, 3),
              FailsWith(ExecutionFailure::NoFacingLevels));
}

TEST(QuotingEngineTieredLevels, RejectsMarketOrderAboveLastLevelQuantity) {
  ASSERT_THAT(market(tiered_asks(), Side::Option::Buy, 18),
              FailsWith(ExecutionFailure::QuantityExceedsQuote));
}

TEST(QuotingEngineTieredLevels, RangesLevelsByQuantityWhateverTheirPrices) {
  const Ladder asks = publish({}, {request_level(10, 8), request_level(5, 9)});

  ASSERT_THAT(market(asks, Side::Option::Buy, 3), SelectsPrice(9));
}

TEST(QuotingEngineTieredLevels,
     ExecutesMarketOrderAtLowestOfAsksWithEqualQuantity) {
  const Ladder asks = publish({}, {request_level(5, 9), request_level(5, 8)});

  ASSERT_THAT(market(asks, Side::Option::Buy, 3), SelectsPrice(8));
}

TEST(QuotingEngineTieredLevels,
     ExecutesMarketOrderAtHighestOfBidsWithEqualQuantity) {
  const Ladder bids = publish({request_level(5, 8), request_level(5, 9)}, {});

  ASSERT_THAT(market(bids, Side::Option::Sell, 3), SelectsPrice(9));
}

TEST(QuotingEngineTieredLevels, RejectsQuotedOrderForZeroQuantity) {
  ASSERT_THAT(buy_quoted(tiered_asks(), 0, 8, "ask-5"),
              FailsWith(ExecutionFailure::QuantityNotPositive));
}

TEST(QuotingEngineTieredLevels, RejectsQuotedOrderAboveLastLevelQuantity) {
  ASSERT_THAT(buy_quoted(tiered_asks(), 18, 11, "ask-15"),
              FailsWith(ExecutionFailure::QuantityExceedsQuote));
}

TEST(QuotingEngineTieredLevels, RejectsQuotedOrderWhosePriceDiffersFromLevel) {
  ASSERT_THAT(buy_quoted(tiered_asks(), 3, 9, "ask-5"),
              FailsWith(ExecutionFailure::PriceMismatch));
}

TEST(QuotingEngineTieredLevels, RejectsQuotedOrderBelowLevelRange) {
  ASSERT_THAT(buy_quoted(tiered_asks(), 3, 9, "ask-10"),
              FailsWith(ExecutionFailure::QuantityOutsideLevelRange));
}

TEST(QuotingEngineTieredLevels, RejectsQuotedOrderAboveLevelRange) {
  ASSERT_THAT(buy_quoted(tiered_asks(), 7, 8, "ask-5"),
              FailsWith(ExecutionFailure::QuantityOutsideLevelRange));
}

TEST(QuotingEngineTieredLevels,
     RejectsQuotedOrderWithLevelIdOfWorseOfLevelsWithEqualQuantity) {
  const Ladder asks = publish({}, {request_level(5, 9), request_level(5, 8)});

  ASSERT_THAT(buy_quoted(asks, 5, 9, entry_id_priced(asks.asks, 9)),
              FailsWith(ExecutionFailure::QuantityOutsideLevelRange));
}

TEST(QuotingEngineTieredLevels, ExecutesQuotedOrderWithinFirstLevelRange) {
  ASSERT_THAT(buy_quoted(tiered_asks(), 3, 8, "ask-5"), SelectsPrice(8));
}

TEST(QuotingEngineTieredLevels, ExecutesQuotedOrderAtFirstLevelQuantity) {
  ASSERT_THAT(buy_quoted(tiered_asks(), 5, 8, "ask-5"), SelectsPrice(8));
}

TEST(QuotingEngineTieredLevels, ExecutesQuotedOrderWithinNextLevelRange) {
  ASSERT_THAT(buy_quoted(tiered_asks(), 7, 9, "ask-10"), SelectsPrice(9));
}

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::trading_system::quoting_engine::test
