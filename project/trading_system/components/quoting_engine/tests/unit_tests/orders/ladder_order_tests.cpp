#include <gmock/gmock.h>

#include <optional>

#include "core/domain/attributes.hpp"
#include "core/tools/time.hpp"
#include "ih/orders/ladder_order.hpp"
#include "protocol/app/order_placement_request.hpp"
#include "protocol/types/session.hpp"
#include "test_utils/matchers.hpp"
#include "test_utils/utils.hpp"

namespace simulator::trading_system::quoting_engine::test {
namespace {

using namespace ::testing;  // NOLINT

// NOLINTBEGIN(*magic-numbers*)

struct QuotingEngineLadderOrder : public Test {
  [[nodiscard]]
  static auto make_request(OrderType::Option order_type)
      -> protocol::OrderPlacementRequest {
    protocol::OrderPlacementRequest request{protocol::Session{
        protocol::fix::Session{protocol::fix::BeginString{"FIXT.1.1"},
                               protocol::fix::SenderCompId{"CLIENT"},
                               protocol::fix::TargetCompId{"SIM"}}}};
    request.side = Side::Option::Sell;
    request.order_type = order_type;
    request.order_quantity = OrderQuantity{7};
    return request;
  }

  [[nodiscard]]
  static auto make_market_request() -> protocol::OrderPlacementRequest {
    return make_request(OrderType::Option::Market);
  }

  [[nodiscard]]
  static auto make_previously_quoted_request()
      -> protocol::OrderPlacementRequest {
    auto request = make_request(OrderType::Option::PreviouslyQuoted);
    request.order_price = OrderPrice{9};
    request.quote_entry_id = MarketEntryId{"level"};
    return request;
  }
};

TEST_F(QuotingEngineLadderOrder, RefusesOrderWithoutSide) {
  auto request = make_market_request();
  request.side = std::nullopt;

  ASSERT_THAT(make_ladder_order(request), FailsWith("side missing"));
}

TEST_F(QuotingEngineLadderOrder, RefusesOrderWithUnsupportedSide) {
  auto request = make_market_request();
  request.side = Side{invalid_enum_value<Side::Option>()};

  ASSERT_THAT(make_ladder_order(request), FailsWith("unsupported side value"));
}

TEST_F(QuotingEngineLadderOrder, RefusesOrderWithoutOrderType) {
  auto request = make_market_request();
  request.order_type = std::nullopt;

  ASSERT_THAT(make_ladder_order(request), FailsWith("order type missing"));
}

TEST_F(QuotingEngineLadderOrder, RefusesLimitOrder) {
  auto request = make_request(OrderType::Option::Limit);
  request.order_price = OrderPrice{9};

  ASSERT_THAT(
      make_ladder_order(request),
      FailsWith("order type Limit is not supported on a quoting listing"));
}

TEST_F(QuotingEngineLadderOrder, RefusesOrderWithoutQuantity) {
  auto request = make_market_request();
  request.order_quantity = std::nullopt;

  ASSERT_THAT(make_ladder_order(request), FailsWith("order quantity missing"));
}

TEST_F(QuotingEngineLadderOrder, RefusesOrderWithTimeInForce) {
  auto request = make_market_request();
  request.time_in_force = TimeInForce::Option::ImmediateOrCancel;

  ASSERT_THAT(make_ladder_order(request),
              FailsWith("time in force is not allowed"));
}

TEST_F(QuotingEngineLadderOrder, RefusesOrderWithExpireTime) {
  auto request = make_market_request();
  request.expire_time = ExpireTime{core::sys_us{}};

  ASSERT_THAT(make_ladder_order(request),
              FailsWith("expire time is not allowed"));
}

TEST_F(QuotingEngineLadderOrder, RefusesOrderWithExpireDate) {
  auto request = make_market_request();
  request.expire_date = ExpireDate{core::local_days{}};

  ASSERT_THAT(make_ladder_order(request),
              FailsWith("expire date is not allowed"));
}

TEST_F(QuotingEngineLadderOrder, RefusesMarketOrderWithPrice) {
  auto request = make_market_request();
  request.order_price = OrderPrice{9};

  ASSERT_THAT(make_ladder_order(request),
              FailsWith("order price is not allowed"));
}

TEST_F(QuotingEngineLadderOrder, RefusesMarketOrderWithQuoteId) {
  auto request = make_market_request();
  request.quote_entry_id = MarketEntryId{"level"};

  ASSERT_THAT(make_ladder_order(request), FailsWith("quote id is not allowed"));
}

TEST_F(QuotingEngineLadderOrder, MakesMarketOrderOfRequestedSideAndQuantity) {
  ASSERT_THAT(
      make_ladder_order(make_market_request()),
      Optional(AllOf(Field(&LadderOrder::side, Eq(Side::Option::Sell)),
                     Field(&LadderOrder::quantity, Eq(OrderQuantity{7})),
                     Field(&LadderOrder::quoted_level, Eq(std::nullopt)))));
}

TEST_F(QuotingEngineLadderOrder, RefusesPreviouslyQuotedOrderWithoutPrice) {
  auto request = make_previously_quoted_request();
  request.order_price = std::nullopt;

  ASSERT_THAT(make_ladder_order(request), FailsWith("order price missing"));
}

TEST_F(QuotingEngineLadderOrder, RefusesPreviouslyQuotedOrderWithoutQuoteId) {
  auto request = make_previously_quoted_request();
  request.quote_entry_id = std::nullopt;

  ASSERT_THAT(make_ladder_order(request), FailsWith("quote id missing"));
}

TEST_F(QuotingEngineLadderOrder, MakesPreviouslyQuotedOrderOfRequestedLevel) {
  ASSERT_THAT(
      make_ladder_order(make_previously_quoted_request()),
      Optional(AllOf(
          Field(&LadderOrder::side, Eq(Side::Option::Sell)),
          Field(&LadderOrder::quantity, Eq(OrderQuantity{7})),
          Field(&LadderOrder::quoted_level,
                Optional(AllOf(Field(&QuotedLevel::price, Eq(OrderPrice{9})),
                               Field(&QuotedLevel::level_id,
                                     Eq(MarketEntryId{"level"}))))))));
}

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::trading_system::quoting_engine::test
