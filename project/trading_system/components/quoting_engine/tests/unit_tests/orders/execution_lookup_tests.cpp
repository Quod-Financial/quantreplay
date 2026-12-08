#include <gmock/gmock.h>

#include <memory>
#include <tuple>
#include <vector>

#include "common/attributes.hpp"
#include "core/domain/attributes.hpp"
#include "ih/ladders/execution_failure.hpp"
#include "ih/ladders/ladder.hpp"
#include "ih/ladders/ladder_book.hpp"
#include "ih/orders/execution_lookup.hpp"
#include "quoting_engine/ladder_id_generator.hpp"
#include "test_utils/matchers.hpp"

namespace simulator::trading_system::quoting_engine::test {
namespace {

using namespace ::testing;  // NOLINT

// NOLINTBEGIN(*magic-numbers*)

// NOLINTBEGIN(modernize-use-trailing-return-type,cppcoreguidelines-avoid-const-or-ref-data-members)
MATCHER_P2(ExecutesLadderAt,
           ladder_id,
           price,
           "executes ladder " + ::testing::PrintToString(ladder_id) +
               " at price " + ::testing::PrintToString(price)) {
  if (!arg.has_value()) {
    *result_listener << "which failed with execution failure "
                     << ::testing::PrintToString(arg.error());
    return false;
  }
  *result_listener << "which executes ladder " << arg->ladder_id.value()
                   << " at price " << arg->price.value();
  return arg->ladder_id == ladder_id &&
         arg->price == ExecutionPrice{static_cast<double>(price)};
}
// NOLINTEND(modernize-use-trailing-return-type,cppcoreguidelines-avoid-const-or-ref-data-members)

struct QuotingEngineExecutionLookup : public Test {
  [[nodiscard]]
  static auto level(double quantity, double price) -> Level {
    return Level{.price = Price{price}, .quantity = Quantity{quantity}};
  }

  auto add_asks(const std::vector<Level>& asks) -> const Ladder& {
    return book.add({}, asks);
  }

  auto add_bids(const std::vector<Level>& bids) -> const Ladder& {
    return book.add(bids, {});
  }

  [[nodiscard]]
  auto buy_market(const ClientId& buyer, double quantity) const
      -> ExecutionLookup {
    return find_market_execution(
        book, buyer, Side::Option::Buy, OrderQuantity{quantity});
  }

  [[nodiscard]]
  auto buy_quoted(const ClientId& buyer,
                  double quantity,
                  double price,
                  const MarketEntryId& level_id) const -> ExecutionLookup {
    return find_previously_quoted_execution(book,
                                            buyer,
                                            Side::Option::Buy,
                                            OrderQuantity{quantity},
                                            OrderPrice{price},
                                            level_id);
  }

  const ClientId client{"CLIENT"};
  const ClientId other_client{"OTHER-CLIENT"};
  LadderBook book{std::make_shared<LadderIdGenerator>()};
};

TEST_F(QuotingEngineExecutionLookup, RejectsMarketOrderWhenNoLadderIsActive) {
  ASSERT_THAT(buy_market(client, 3),
              FailsWith(ExecutionFailure::NoExecutableQuote));
}

TEST_F(QuotingEngineExecutionLookup,
       RejectsMarketOrderWhenClientExecutedLatestLadderButNotEarlierOne) {
  add_asks({level(5, 8)});
  const LadderId latest_id = add_asks({level(5, 9)}).identifier;
  book.record_execution(latest_id, client);

  ASSERT_THAT(buy_market(client, 3),
              FailsWith(ExecutionFailure::QuoteAlreadyExecuted));
}

TEST_F(QuotingEngineExecutionLookup,
       ChecksClientExecutionOfLatestLadderBeforeItsLevels) {
  const LadderId latest_id = add_asks({level(5, 8)}).identifier;
  book.record_execution(latest_id, client);

  ASSERT_THAT(buy_market(client, 18),
              FailsWith(ExecutionFailure::QuoteAlreadyExecuted));
}

TEST_F(QuotingEngineExecutionLookup,
       RejectsMarketOrderWhenLatestLadderHasNoFacingLevels) {
  add_asks({level(5, 8)});
  add_bids({level(5, 7)});

  ASSERT_THAT(buy_market(client, 3),
              FailsWith(ExecutionFailure::NoFacingLevels));
}

TEST_F(QuotingEngineExecutionLookup, ExecutesMarketOrderAgainstLatestLadder) {
  add_bids({level(5, 7)});
  const LadderId latest_id = book.add({level(5, 8)}, {level(5, 9)}).identifier;

  ASSERT_THAT(
      find_market_execution(book, client, Side::Option::Sell, OrderQuantity{3}),
      ExecutesLadderAt(latest_id, 8));
}

TEST_F(
    QuotingEngineExecutionLookup,
    ExecutesMarketOrderAgainstLatestActiveLadderAfterLatestLadderIsCancelled) {
  const LadderId earlier_id = add_asks({level(5, 8)}).identifier;
  const LadderId cancelled_id = add_asks({level(5, 9)}).identifier;
  std::ignore = book.remove(cancelled_id);

  ASSERT_THAT(buy_market(client, 3), ExecutesLadderAt(earlier_id, 8));
}

TEST_F(QuotingEngineExecutionLookup,
       ExecutesMarketOrderAgainstLadderExecutedByAnotherClient) {
  add_asks({level(5, 8)});
  const LadderId latest_id = add_asks({level(5, 9)}).identifier;
  book.record_execution(latest_id, other_client);

  ASSERT_THAT(buy_market(client, 3), ExecutesLadderAt(latest_id, 9));
}

TEST_F(QuotingEngineExecutionLookup,
       RejectsQuotedOrderWithLevelIdOfCancelledLadder) {
  const Ladder& cancelled = add_asks({level(5, 8)});
  const LadderId cancelled_id = cancelled.identifier;
  const MarketEntryId level_id = cancelled.asks.front().entry_id;
  std::ignore = book.remove(cancelled_id);

  ASSERT_THAT(buy_quoted(client, 3, 8, level_id),
              FailsWith(ExecutionFailure::QuoteNotFound));
}

TEST_F(QuotingEngineExecutionLookup, RejectsQuotedOrderWithLevelIdOfOtherSide) {
  const MarketEntryId bid_id =
      book.add({level(5, 8)}, {level(5, 9)}).bids.front().entry_id;

  ASSERT_THAT(buy_quoted(client, 3, 8, bid_id),
              FailsWith(ExecutionFailure::QuoteNotFound));
}

TEST_F(QuotingEngineExecutionLookup,
       RejectsQuotedOrderWithLevelIdOfOtherSideOfLadderExecutedByClient) {
  const Ladder& executed = book.add({level(5, 8)}, {level(5, 9)});
  const MarketEntryId bid_id = executed.bids.front().entry_id;
  book.record_execution(executed.identifier, client);

  ASSERT_THAT(buy_quoted(client, 3, 8, bid_id),
              FailsWith(ExecutionFailure::QuoteNotFound));
}

TEST_F(QuotingEngineExecutionLookup,
       RejectsQuotedOrderOnLadderExecutedByClient) {
  const Ladder& executed = add_asks({level(5, 8)});
  const MarketEntryId level_id = executed.asks.front().entry_id;
  book.record_execution(executed.identifier, client);

  ASSERT_THAT(buy_quoted(client, 3, 8, level_id),
              FailsWith(ExecutionFailure::QuoteAlreadyExecuted));
}

TEST_F(QuotingEngineExecutionLookup,
       ExecutesQuotedOrderAgainstLevelOfEarlierLadder) {
  const Ladder& earlier = add_asks({level(5, 8), level(10, 9)});
  const LadderId earlier_id = earlier.identifier;
  const MarketEntryId level_id = earlier.asks.back().entry_id;
  add_asks({level(10, 7)});

  ASSERT_THAT(buy_quoted(client, 7, 9, level_id),
              ExecutesLadderAt(earlier_id, 9));
}

TEST_F(QuotingEngineExecutionLookup,
       ExecutesQuotedOrderOnLadderExecutedByAnotherClient) {
  const Ladder& executed = add_asks({level(5, 8)});
  const LadderId executed_id = executed.identifier;
  const MarketEntryId level_id = executed.asks.front().entry_id;
  book.record_execution(executed_id, other_client);

  ASSERT_THAT(buy_quoted(client, 3, 8, level_id),
              ExecutesLadderAt(executed_id, 8));
}

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::trading_system::quoting_engine::test
