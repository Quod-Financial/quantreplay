#include <gmock/gmock.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "common/attributes.hpp"
#include "core/domain/attributes.hpp"
#include "core/domain/instrument_descriptor.hpp"
#include "core/domain/party.hpp"
#include "idgen/order_id.hpp"
#include "ih/actions/ladder_actions.hpp"
#include "ih/ladders/ladder.hpp"
#include "ih/ladders/ladder_book.hpp"
#include "middleware/channels/trading_reply_channel.hpp"
#include "mocks/trading_reply_receiver_mock.hpp"
#include "protocol/app/execution_report.hpp"
#include "protocol/app/order_placement_confirmation.hpp"
#include "protocol/app/order_placement_reject.hpp"
#include "protocol/app/order_placement_request.hpp"
#include "protocol/types/session.hpp"
#include "quoting_engine/ladder_id_generator.hpp"

namespace simulator::trading_system::quoting_engine::test {
namespace {

using namespace ::testing;  // NOLINT

// NOLINTBEGIN(*magic-numbers*)

struct QuotingEngineOrderExecutionAction : public Test {
  [[nodiscard]]
  static auto make_session() -> protocol::Session {
    return protocol::Session{
        protocol::fix::Session{protocol::fix::BeginString{"FIXT.1.1"},
                               protocol::fix::SenderCompId{"CLIENT"},
                               protocol::fix::TargetCompId{"SIM"}}};
  }

  [[nodiscard]]
  static auto make_market_order() -> protocol::OrderPlacementRequest {
    protocol::OrderPlacementRequest request{make_session()};
    request.instrument.symbol = Symbol{"EUR/USD"};
    request.parties = {Party{PartyId{"party"},
                             PartyIdSource::Option::Proprietary,
                             PartyRole::Option::ExecutingFirm}};
    request.client_order_id = ClientOrderId{"client-order"};
    request.side = Side::Option::Buy;
    request.order_type = OrderType::Option::Market;
    request.order_quantity = OrderQuantity{7};
    return request;
  }

  [[nodiscard]]
  static auto make_previously_quoted_order(const MarketEntryId& level_id)
      -> protocol::OrderPlacementRequest {
    auto request = make_market_order();
    request.order_type = OrderType::Option::PreviouslyQuoted;
    request.order_price = OrderPrice{9};
    request.quote_entry_id = level_id;
    return request;
  }

  [[nodiscard]]
  static auto level(double quantity, double price) -> Level {
    return Level{.price = Price{price}, .quantity = Quantity{quantity}};
  }

  [[nodiscard]]
  static auto IsRejectedAs(const std::string& text) {
    return ElementsAre(Field(&protocol::OrderPlacementReject::reject_text,
                             Optional(Eq(RejectText{text}))));
  }

  auto add_ladder() -> const Ladder& {
    return ladders.add({level(5, 7), level(10, 6)},
                       {level(5, 8), level(10, 9)});
  }

  auto execute(const protocol::OrderPlacementRequest& request) -> void {
    execute_order(ladders, order_ids, request);
  }

  NiceMock<TradingReplyReceiverMock> reply_receiver;
  LadderBook ladders{std::make_shared<LadderIdGenerator>()};
  idgen::OrderIdContext order_ids{idgen::make_order_id_generation_ctx()};
  std::vector<protocol::OrderPlacementReject> rejects;
  std::vector<protocol::OrderPlacementConfirmation> confirmations;
  std::vector<protocol::ExecutionReport> fills;

 private:
  auto SetUp() -> void override {
    middleware::bind_trading_reply_channel(
        std::shared_ptr<middleware::TradingReplyReceiver>{
            std::addressof(reply_receiver), [](auto* /*pointer*/) {}});

    ON_CALL(reply_receiver, process(A<protocol::OrderPlacementReject>()))
        .WillByDefault(Invoke([this](protocol::OrderPlacementReject reject) {
          rejects.push_back(std::move(reject));
        }));
    ON_CALL(reply_receiver, process(A<protocol::OrderPlacementConfirmation>()))
        .WillByDefault(
            Invoke([this](protocol::OrderPlacementConfirmation confirmation) {
              confirmations.push_back(std::move(confirmation));
            }));
    ON_CALL(reply_receiver, process(A<protocol::ExecutionReport>()))
        .WillByDefault(Invoke([this](protocol::ExecutionReport report) {
          fills.push_back(std::move(report));
        }));
  }

  auto TearDown() -> void override {
    middleware::release_trading_reply_channel();
  }
};

TEST_F(QuotingEngineOrderExecutionAction, RejectsInvalidOrderWithViolation) {
  auto request = make_market_order();
  request.side = std::nullopt;

  execute(request);

  ASSERT_THAT(rejects, IsRejectedAs("side missing"));
}

TEST_F(QuotingEngineOrderExecutionAction, DoesNotExecuteInvalidOrder) {
  add_ladder();
  auto request = make_market_order();
  request.order_quantity = std::nullopt;

  execute(request);

  ASSERT_THAT(fills, IsEmpty());
  ASSERT_THAT(ladders.ladders(),
              ElementsAre(Field(&Ladder::executors, IsEmpty())));
}

TEST_F(QuotingEngineOrderExecutionAction, RejectsOrderOfGenerator) {
  add_ladder();
  auto request = make_market_order();
  request.session = protocol::Session{protocol::generator::Session{}};

  execute(request);

  ASSERT_THAT(
      rejects,
      IsRejectedAs(
          "orders of the generator are not supported on a quoting listing"));
}

TEST_F(QuotingEngineOrderExecutionAction, RejectsOrderWithoutActiveLadder) {
  execute(make_market_order());

  ASSERT_THAT(rejects, IsRejectedAs("no executable quote"));
}

TEST_F(QuotingEngineOrderExecutionAction, RejectsOrderWithUnknownLevelId) {
  add_ladder();

  execute(make_previously_quoted_order(MarketEntryId{"unknown"}));

  ASSERT_THAT(rejects, IsRejectedAs("quote not found"));
}

TEST_F(QuotingEngineOrderExecutionAction,
       RejectsOrderAgainstLadderExecutedByClient) {
  ladders.record_execution(add_ladder().identifier, ClientId{"CLIENT"});

  execute(make_market_order());

  ASSERT_THAT(rejects, IsRejectedAs("quote already executed by this client"));
}

TEST_F(QuotingEngineOrderExecutionAction, RejectsOrderWithNonPositiveQuantity) {
  add_ladder();
  auto request = make_market_order();
  request.order_quantity = OrderQuantity{0};

  execute(request);

  ASSERT_THAT(rejects, IsRejectedAs("order quantity must be positive"));
}

TEST_F(QuotingEngineOrderExecutionAction, RejectsOrderWithoutFacingLevels) {
  ladders.add({level(5, 7)}, {});

  execute(make_market_order());

  ASSERT_THAT(rejects,
              IsRejectedAs("quote has no levels facing the order side"));
}

TEST_F(QuotingEngineOrderExecutionAction, RejectsOrderExceedingLadder) {
  add_ladder();
  auto request = make_market_order();
  request.order_quantity = OrderQuantity{18};

  execute(request);

  ASSERT_THAT(rejects, IsRejectedAs("quantity exceeds the quote"));
}

TEST_F(QuotingEngineOrderExecutionAction,
       RejectsOrderWithPriceMismatchingLevel) {
  auto request =
      make_previously_quoted_order(add_ladder().asks.back().entry_id);
  request.order_price = OrderPrice{8};

  execute(request);

  ASSERT_THAT(rejects, IsRejectedAs("price does not match the quote level"));
}

TEST_F(QuotingEngineOrderExecutionAction, RejectsOrderOutsideLevelRange) {
  auto request =
      make_previously_quoted_order(add_ladder().asks.back().entry_id);
  request.order_quantity = OrderQuantity{3};

  execute(request);

  ASSERT_THAT(rejects,
              IsRejectedAs("quantity is outside the quote level range"));
}

TEST_F(QuotingEngineOrderExecutionAction,
       AssignsVenueOrderIdAndExecutionIdToReject) {
  execute(make_market_order());

  ASSERT_THAT(
      rejects,
      ElementsAre(AllOf(Field(&protocol::OrderPlacementReject::venue_order_id,
                              Ne(std::nullopt)),
                        Field(&protocol::OrderPlacementReject::execution_id,
                              Ne(std::nullopt)))));
}

TEST_F(QuotingEngineOrderExecutionAction,
       SendsNoExecutionReportsForRejectedOrder) {
  execute(make_market_order());

  ASSERT_THAT(confirmations, IsEmpty());
  ASSERT_THAT(fills, IsEmpty());
}

TEST_F(QuotingEngineOrderExecutionAction,
       DoesNotRecordExecutionOfRejectedOrder) {
  add_ladder();
  auto request = make_market_order();
  request.order_quantity = OrderQuantity{18};

  execute(request);

  ASSERT_THAT(ladders.ladders(),
              ElementsAre(Field(&Ladder::executors, IsEmpty())));
}

TEST_F(QuotingEngineOrderExecutionAction,
       RecordsExecutionOfExecutedLadderBySender) {
  const MarketEntryId level_id = add_ladder().asks.back().entry_id;
  ladders.add({}, {level(10, 7)});

  execute(make_previously_quoted_order(level_id));

  ASSERT_THAT(
      ladders.ladders(),
      ElementsAre(Field(&Ladder::executors, ElementsAre(ClientId{"CLIENT"})),
                  Field(&Ladder::executors, IsEmpty())));
}

TEST_F(QuotingEngineOrderExecutionAction,
       FillsMarketOrderAtLadderLevelOfItsSideAndQuantity) {
  add_ladder();

  execute(make_market_order());

  ASSERT_THAT(
      fills,
      ElementsAre(AllOf(Field(&protocol::ExecutionReport::execution_price,
                              Optional(Eq(ExecutionPrice{9}))),
                        Field(&protocol::ExecutionReport::average_price,
                              Optional(Eq(AveragePrice{9}))))));
}

TEST_F(QuotingEngineOrderExecutionAction,
       FillsPreviouslyQuotedOrderAtQuotedLevel) {
  const MarketEntryId level_id = add_ladder().asks.back().entry_id;
  ladders.add({}, {level(10, 7)});

  execute(make_previously_quoted_order(level_id));

  ASSERT_THAT(fills,
              ElementsAre(Field(&protocol::ExecutionReport::execution_price,
                                Optional(Eq(ExecutionPrice{9})))));
}

TEST_F(QuotingEngineOrderExecutionAction, ReportsNewOrderBeforeFill) {
  add_ladder();

  InSequence sequence;
  EXPECT_CALL(reply_receiver,
              process(A<protocol::OrderPlacementConfirmation>()));
  EXPECT_CALL(reply_receiver, process(A<protocol::ExecutionReport>()));

  execute(make_market_order());
}

TEST_F(QuotingEngineOrderExecutionAction, ReportsNewOrderWithItsAttributes) {
  add_ladder();

  execute(make_market_order());

  ASSERT_THAT(confirmations,
              ElementsAre(AllOf(
                  Field(&protocol::OrderPlacementConfirmation::session,
                        Eq(make_session())),
                  Field(&protocol::OrderPlacementConfirmation::client_order_id,
                        Optional(Eq(ClientOrderId{"client-order"}))),
                  Field(&protocol::OrderPlacementConfirmation::side,
                        Optional(Eq(Side::Option::Buy))),
                  Field(&protocol::OrderPlacementConfirmation::order_quantity,
                        Optional(Eq(OrderQuantity{7}))),
                  Field(&protocol::OrderPlacementConfirmation::order_type,
                        Optional(Eq(OrderType::Option::Market))))));
}

TEST_F(QuotingEngineOrderExecutionAction, ReportsFillWithOrderAttributes) {
  execute(make_previously_quoted_order(add_ladder().asks.back().entry_id));

  ASSERT_THAT(
      fills,
      ElementsAre(
          AllOf(Field(&protocol::ExecutionReport::session, Eq(make_session())),
                Field(&protocol::ExecutionReport::client_order_id,
                      Optional(Eq(ClientOrderId{"client-order"}))),
                Field(&protocol::ExecutionReport::side,
                      Optional(Eq(Side::Option::Buy))),
                Field(&protocol::ExecutionReport::order_quantity,
                      Optional(Eq(OrderQuantity{7}))),
                Field(&protocol::ExecutionReport::order_type,
                      Optional(Eq(OrderType::Option::PreviouslyQuoted))))));
}

TEST_F(QuotingEngineOrderExecutionAction, ReportsInstrumentAndPartiesOfOrder) {
  add_ladder();
  const auto request = make_market_order();

  execute(request);

  ASSERT_THAT(confirmations, SizeIs(1));
  ASSERT_THAT(fills, SizeIs(1));
  EXPECT_EQ(confirmations.front().instrument, request.instrument);
  EXPECT_EQ(confirmations.front().parties, request.parties);
  EXPECT_EQ(fills.front().instrument, request.instrument);
  EXPECT_EQ(fills.front().parties, request.parties);
}

TEST_F(QuotingEngineOrderExecutionAction, FillsWholeOrderQuantity) {
  add_ladder();

  execute(make_market_order());

  ASSERT_THAT(
      fills,
      ElementsAre(AllOf(Field(&protocol::ExecutionReport::execution_type,
                              Optional(Eq(ExecutionType::Option::OrderTraded))),
                        Field(&protocol::ExecutionReport::order_status,
                              Optional(Eq(OrderStatus::Option::Filled))),
                        Field(&protocol::ExecutionReport::executed_quantity,
                              Optional(Eq(ExecutedQuantity{7}))),
                        Field(&protocol::ExecutionReport::cum_executed_quantity,
                              Optional(Eq(CumExecutedQuantity{7}))),
                        Field(&protocol::ExecutionReport::leaves_quantity,
                              Optional(Eq(LeavesQuantity{0}))))));
}

TEST_F(QuotingEngineOrderExecutionAction, ReportsPriceOfPreviouslyQuotedOrder) {
  execute(make_previously_quoted_order(add_ladder().asks.back().entry_id));

  ASSERT_THAT(
      confirmations,
      ElementsAre(Field(&protocol::OrderPlacementConfirmation::order_price,
                        Optional(Eq(OrderPrice{9})))));
  ASSERT_THAT(fills,
              ElementsAre(Field(&protocol::ExecutionReport::order_price,
                                Optional(Eq(OrderPrice{9})))));
}

TEST_F(QuotingEngineOrderExecutionAction, ReportsNoPriceOfMarketOrder) {
  add_ladder();

  execute(make_market_order());

  ASSERT_THAT(
      confirmations,
      ElementsAre(Field(&protocol::OrderPlacementConfirmation::order_price,
                        Eq(std::nullopt))));
  ASSERT_THAT(fills,
              ElementsAre(Field(&protocol::ExecutionReport::order_price,
                                Eq(std::nullopt))));
}

TEST_F(QuotingEngineOrderExecutionAction,
       ReportsSameVenueOrderIdInNewOrderAndFill) {
  add_ladder();

  execute(make_market_order());

  ASSERT_THAT(confirmations, SizeIs(1));
  ASSERT_THAT(fills, SizeIs(1));
  ASSERT_THAT(confirmations.front().venue_order_id,
              AllOf(Ne(std::nullopt), Eq(fills.front().venue_order_id)));
}

TEST_F(QuotingEngineOrderExecutionAction,
       ReportsDistinctExecutionIdsInNewOrderAndFill) {
  add_ladder();

  execute(make_market_order());

  ASSERT_THAT(confirmations, SizeIs(1));
  ASSERT_THAT(fills, SizeIs(1));
  ASSERT_THAT(fills.front().execution_id, Ne(std::nullopt));
  ASSERT_THAT(confirmations.front().execution_id,
              AllOf(Ne(std::nullopt), Ne(fills.front().execution_id)));
}

TEST_F(QuotingEngineOrderExecutionAction,
       AssignsDistinctVenueOrderIdsToSuccessiveOrders) {
  add_ladder();
  execute(make_market_order());
  add_ladder();

  execute(make_market_order());

  ASSERT_THAT(fills, SizeIs(2));
  ASSERT_THAT(fills[0].venue_order_id,
              AllOf(Ne(std::nullopt), Ne(fills[1].venue_order_id)));
}

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::trading_system::quoting_engine::test
