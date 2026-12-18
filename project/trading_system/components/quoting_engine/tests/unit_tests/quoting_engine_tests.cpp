#include <gmock/gmock.h>

#include <algorithm>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "common/attributes.hpp"
#include "common/instrument.hpp"
#include "core/domain/attributes.hpp"
#include "core/domain/instrument_descriptor.hpp"
#include "core/domain/market_data_entry.hpp"
#include "core/tools/price_tick_ranges.hpp"
#include "middleware/channels/trading_reply_channel.hpp"
#include "middleware/routing/trading_reply_channel.hpp"
#include "mocks/trading_reply_receiver_mock.hpp"
#include "protocol/admin/ladder.hpp"
#include "protocol/app/execution_report.hpp"
#include "protocol/app/market_data_request.hpp"
#include "protocol/app/market_data_snapshot.hpp"
#include "protocol/app/order_placement_reject.hpp"
#include "protocol/app/order_placement_request.hpp"
#include "protocol/app/security_status.hpp"
#include "protocol/app/security_status_request.hpp"
#include "protocol/app/session_terminated_event.hpp"
#include "protocol/types/session.hpp"
#include "quoting_engine/ladder_id_generator.hpp"
#include "quoting_engine/quoting_engine.hpp"
#include "test_utils/inline_service.hpp"

namespace simulator::trading_system::quoting_engine::test {
namespace {

using namespace ::testing;  // NOLINT

[[nodiscard]]
auto make_quoting_instrument() -> Instrument {
  Instrument instrument;
  instrument.engine_type = EngineType::Quoting;
  return instrument;
}

struct QuotingEngineRequests : public Test {
  [[nodiscard]]
  static auto make_session() -> protocol::Session {
    return protocol::Session{
        protocol::fix::Session{protocol::fix::BeginString{"FIXT.1.1"},
                               protocol::fix::SenderCompId{"CLIENT"},
                               protocol::fix::TargetCompId{"SIM"}}};
  }

  template <typename RequestType>
  [[nodiscard]]
  static auto make_request() -> RequestType {
    return RequestType{make_session()};
  }

  [[nodiscard]]
  static auto make_security_status_request(MdSubscriptionRequestType type)
      -> protocol::SecurityStatusRequest {
    auto request = make_request<protocol::SecurityStatusRequest>();
    request.request_id = SecurityStatusReqId{"status-request"};
    request.request_type = type;
    return request;
  }

  [[nodiscard]]
  static auto IsOpenStatus() {
    return AllOf(Field(&protocol::SecurityStatus::trading_phase,
                       Optional(Eq(TradingPhase::Option::Open))),
                 Field(&protocol::SecurityStatus::trading_status,
                       Optional(Eq(TradingStatus::Option::Resume))));
  }

  NiceMock<TradingReplyReceiverMock> reply_receiver;
  InlineService executor;
  QuotingEngine engine{make_quoting_instrument(),
                       std::make_shared<LadderIdGenerator>(),
                       executor};

 private:
  auto SetUp() -> void override {
    middleware::bind_trading_reply_channel(
        std::shared_ptr<middleware::TradingReplyReceiver>{
            std::addressof(reply_receiver), [](auto* /*pointer*/) {}});
  }

  auto TearDown() -> void override {
    middleware::release_trading_reply_channel();
  }
};

TEST_F(QuotingEngineRequests, ReportsOpenSecurityStatusOnSnapshotRequest) {
  EXPECT_CALL(reply_receiver,
              process(Matcher<protocol::SecurityStatus>(IsOpenStatus())));

  engine.execute(make_security_status_request(
      MdSubscriptionRequestType::Option::Snapshot));
}

TEST_F(QuotingEngineRequests, ReportsOpenSecurityStatusOnSubscriptionRequest) {
  EXPECT_CALL(reply_receiver,
              process(Matcher<protocol::SecurityStatus>(IsOpenStatus())));

  engine.execute(make_security_status_request(
      MdSubscriptionRequestType::Option::Subscribe));
}

TEST_F(QuotingEngineRequests,
       DropsSecurityStatusSubscriptionsOfTerminatedSession) {
  engine.execute(make_security_status_request(
      MdSubscriptionRequestType::Option::Subscribe));
  engine.handle(protocol::SessionTerminatedEvent{make_session()});

  EXPECT_CALL(reply_receiver, process(A<protocol::BusinessMessageReject>()))
      .Times(0);
  EXPECT_CALL(reply_receiver, process(A<protocol::SecurityStatus>()));

  engine.execute(make_security_status_request(
      MdSubscriptionRequestType::Option::Subscribe));
}

// NOLINTBEGIN(*magic-numbers*)

struct QuotingEngineLadderPublication : public Test {
  [[nodiscard]]
  static auto make_entry(double price, double quantity)
      -> protocol::LadderLevel {
    return protocol::LadderLevel{.price = Price{price},
                                 .quantity = Quantity{quantity}};
  }

  [[nodiscard]]
  static auto make_request(std::vector<protocol::LadderLevel> bids,
                           std::vector<protocol::LadderLevel> asks)
      -> protocol::LadderPublicationRequest {
    protocol::LadderPublicationRequest request;
    request.bids = std::move(bids);
    request.asks = std::move(asks);
    return request;
  }

  [[nodiscard]]
  static auto make_valid_request() -> protocol::LadderPublicationRequest {
    return make_request({make_entry(1.25, 100)}, {make_entry(1.5, 200)});
  }

  [[nodiscard]]
  auto publish(const protocol::LadderPublicationRequest& request)
      -> protocol::LadderPublicationReply {
    protocol::LadderPublicationReply reply;
    engine.execute(request, reply);
    return reply;
  }

  [[nodiscard]]
  auto publish_valid_ladder() -> std::optional<LadderId> {
    return publish(make_valid_request()).ladder_id;
  }

  [[nodiscard]]
  static auto make_tick_constrained_instrument() -> Instrument {
    Instrument instrument;
    instrument.price_tick_ranges = core::PriceTickRanges{{.tick_size = 0.25}};
    instrument.engine_type = EngineType::Quoting;
    return instrument;
  }

  InlineService executor;
  QuotingEngine engine{make_tick_constrained_instrument(),
                       std::make_shared<LadderIdGenerator>(),
                       executor};
};

TEST_F(QuotingEngineLadderPublication, RefusesInvalidLadderAsInvalidRequest) {
  const auto reply = publish(make_request({}, {}));

  ASSERT_THAT(
      reply.result,
      Optional(protocol::LadderPublicationReply::Result::InvalidRequest));
  ASSERT_EQ(reply.error_message, "quote has neither bids nor asks");
}

TEST_F(QuotingEngineLadderPublication,
       ValidatesLadderAgainstListingConstraints) {
  const auto reply = publish(make_request({make_entry(1.3, 100)}, {}));

  ASSERT_THAT(
      reply.result,
      Optional(protocol::LadderPublicationReply::Result::InvalidRequest));
  ASSERT_EQ(reply.error_message, "bid price tick constraint violated");
}

TEST_F(QuotingEngineLadderPublication, PublishesValidLadder) {
  const auto reply = publish(make_valid_request());

  ASSERT_THAT(reply.result,
              Optional(protocol::LadderPublicationReply::Result::Published));
}

TEST_F(QuotingEngineLadderPublication, RepliesWithLadderIdOfPublishedLadder) {
  const auto reply = publish(make_valid_request());

  ASSERT_TRUE(reply.ladder_id.has_value());
}

TEST_F(QuotingEngineLadderPublication, RepliesWithoutLadderIdToRefusedLadder) {
  const auto reply = publish(make_request({}, {}));

  ASSERT_EQ(reply.ladder_id, std::nullopt);
}

TEST_F(QuotingEngineLadderPublication,
       AssignsDistinctLadderIdsToSuccessiveLadders) {
  const auto first_ladder_id = publish_valid_ladder();
  const auto second_ladder_id = publish_valid_ladder();

  ASSERT_THAT(second_ladder_id, Ne(std::nullopt));
  ASSERT_THAT(first_ladder_id, AllOf(Ne(std::nullopt), Ne(second_ladder_id)));
}

struct QuotingEngineLadderCancellation : public QuotingEngineLadderPublication {
  [[nodiscard]]
  auto publish_ladder() -> LadderId {
    const auto ladder_id = publish_valid_ladder();
    EXPECT_TRUE(ladder_id.has_value());
    return ladder_id.value_or(LadderId{"unpublished"});
  }

  [[nodiscard]]
  auto cancel(const LadderId& ladder_id) -> protocol::LadderCancellationReply {
    protocol::LadderCancellationReply reply;
    engine.execute(protocol::LadderCancellationRequest{.ladder_id = ladder_id},
                   reply);
    return reply;
  }
};

TEST_F(QuotingEngineLadderCancellation,
       RepliesLadderNotFoundOnCancellationOfUnknownLadder) {
  std::ignore = publish_ladder();

  ASSERT_THAT(
      cancel(LadderId{"unknown"}).result,
      Optional(protocol::LadderCancellationReply::Result::LadderNotFound));
}

TEST_F(QuotingEngineLadderCancellation,
       RepliesCancelledOnCancellationOfPublishedLadder) {
  ASSERT_THAT(cancel(publish_ladder()).result,
              Optional(protocol::LadderCancellationReply::Result::Cancelled));
}

struct QuotingEngineMarketData : public Test {
  [[nodiscard]]
  static auto make_session() -> protocol::Session {
    return protocol::Session{
        protocol::fix::Session{protocol::fix::BeginString{"FIXT.1.1"},
                               protocol::fix::SenderCompId{"CLIENT"},
                               protocol::fix::TargetCompId{"SIM"}}};
  }

  [[nodiscard]]
  static auto make_subscription() -> protocol::MarketDataRequest {
    protocol::MarketDataRequest request{make_session()};
    request.request_id = MdRequestId{"md-request"};
    request.request_type = MdSubscriptionRequestType::Option::Subscribe;
    InstrumentDescriptor instrument;
    instrument.symbol = Symbol{"EUR/USD"};
    request.instruments.push_back(std::move(instrument));
    request.market_data_types = {MdEntryType{MdEntryType::Option::Bid},
                                 MdEntryType{MdEntryType::Option::Offer}};
    request.market_depth = MarketDepth{0};
    request.update_type = MarketDataUpdateType::Option::Snapshot;
    return request;
  }

  [[nodiscard]]
  static auto make_entry(double price, double quantity)
      -> protocol::LadderLevel {
    return protocol::LadderLevel{.price = Price{price},
                                 .quantity = Quantity{quantity}};
  }

  [[nodiscard]]
  static auto make_entry(double price) -> protocol::LadderLevel {
    return make_entry(price, 100);
  }

  [[nodiscard]]
  static auto prices_of(const protocol::MarketDataSnapshot& snapshot)
      -> std::vector<std::optional<Price>> {
    std::vector<std::optional<Price>> prices;
    std::ranges::transform(snapshot.market_data_entries,
                           std::back_inserter(prices),
                           &MarketDataEntry::price);
    return prices;
  }

  auto publish(std::vector<protocol::LadderLevel> bids,
               std::vector<protocol::LadderLevel> asks) -> LadderId {
    protocol::LadderPublicationRequest request;
    request.bids = std::move(bids);
    request.asks = std::move(asks);
    protocol::LadderPublicationReply reply;
    engine.execute(request, reply);
    EXPECT_TRUE(reply.ladder_id.has_value());
    return reply.ladder_id.value_or(LadderId{"unpublished"});
  }

  auto cancel(const LadderId& ladder_id) -> void {
    protocol::LadderCancellationReply reply;
    engine.execute(protocol::LadderCancellationRequest{.ladder_id = ladder_id},
                   reply);
  }

  auto publish_ladder() -> void {
    publish({make_entry(1.25)}, {make_entry(1.5)});
  }

  NiceMock<TradingReplyReceiverMock> reply_receiver;
  InlineService executor;
  QuotingEngine engine{make_quoting_instrument(),
                       std::make_shared<LadderIdGenerator>(),
                       executor};
  std::vector<protocol::MarketDataSnapshot> snapshots;

 private:
  auto SetUp() -> void override {
    middleware::bind_trading_reply_channel(
        std::shared_ptr<middleware::TradingReplyReceiver>{
            std::addressof(reply_receiver), [](auto* /*pointer*/) {}});

    ON_CALL(reply_receiver, process(A<protocol::MarketDataSnapshot>()))
        .WillByDefault(Invoke([this](protocol::MarketDataSnapshot snapshot) {
          snapshots.push_back(std::move(snapshot));
        }));
  }

  auto TearDown() -> void override {
    middleware::release_trading_reply_channel();
  }
};

TEST_F(QuotingEngineMarketData, SendsLatestLadderOnSubscription) {
  publish({make_entry(1.0)}, {make_entry(2.0)});
  publish({make_entry(1.25)}, {make_entry(1.5)});

  engine.execute(make_subscription());

  ASSERT_THAT(snapshots, SizeIs(1));
  ASSERT_THAT(prices_of(snapshots.front()),
              UnorderedElementsAre(Price{1.25}, Price{1.5}));
}

TEST_F(QuotingEngineMarketData, StreamsPublishedLadderToSubscription) {
  engine.execute(make_subscription());
  snapshots.clear();

  publish({make_entry(1.25)}, {make_entry(1.5)});

  ASSERT_THAT(snapshots, SizeIs(1));
  ASSERT_THAT(prices_of(snapshots.front()),
              UnorderedElementsAre(Price{1.25}, Price{1.5}));
}

TEST_F(QuotingEngineMarketData,
       StreamsPublishedLadderLevelsByAscendingQuantity) {
  engine.execute(make_subscription());
  snapshots.clear();

  publish({make_entry(1.25, 200), make_entry(1.0, 100)},
          {make_entry(1.5, 200), make_entry(1.75, 100)});

  ASSERT_THAT(snapshots, SizeIs(1));
  ASSERT_THAT(prices_of(snapshots.front()),
              ElementsAre(Price{1.0}, Price{1.25}, Price{1.75}, Price{1.5}));
}

TEST_F(QuotingEngineMarketData, StopsStreamingToTerminatedSession) {
  engine.execute(make_subscription());
  engine.handle(protocol::SessionTerminatedEvent{make_session()});
  snapshots.clear();

  publish_ladder();

  ASSERT_THAT(snapshots, IsEmpty());
}

TEST_F(QuotingEngineMarketData,
       SendsEarlierActiveLadderOnSubscriptionAfterLatestLadderIsCancelled) {
  publish({make_entry(1.0)}, {make_entry(2.0)});
  cancel(publish({make_entry(1.25)}, {make_entry(1.5)}));

  engine.execute(make_subscription());

  ASSERT_THAT(snapshots, SizeIs(1));
  ASSERT_THAT(prices_of(snapshots.front()),
              UnorderedElementsAre(Price{1.0}, Price{2.0}));
}

TEST_F(QuotingEngineMarketData,
       SendsEmptySnapshotOnSubscriptionAfterOnlyLadderIsCancelled) {
  cancel(publish({make_entry(1.25)}, {make_entry(1.5)}));

  engine.execute(make_subscription());

  ASSERT_THAT(snapshots, SizeIs(1));
  ASSERT_THAT(snapshots.front().market_data_entries, IsEmpty());
}

struct QuotingEngineOrderExecution : public Test {
  [[nodiscard]]
  static auto make_order(std::string sender_comp_id)
      -> protocol::OrderPlacementRequest {
    protocol::OrderPlacementRequest request{
        protocol::Session{protocol::fix::Session{
            protocol::fix::BeginString{"FIXT.1.1"},
            protocol::fix::SenderCompId{std::move(sender_comp_id)},
            protocol::fix::TargetCompId{"SIM"}}}};
    request.side = Side::Option::Buy;
    request.order_type = OrderType::Option::Market;
    request.order_quantity = OrderQuantity{7};
    return request;
  }

  auto publish_ladder() -> void {
    protocol::LadderPublicationRequest request;
    request.asks = {
        protocol::LadderLevel{.price = Price{8}, .quantity = Quantity{5}},
        protocol::LadderLevel{.price = Price{9}, .quantity = Quantity{10}}};
    protocol::LadderPublicationReply reply;
    engine.execute(request, reply);
  }

  [[nodiscard]]
  static auto IsRejectedAs(const std::string& text) {
    return ElementsAre(Field(&protocol::OrderPlacementReject::reject_text,
                             Optional(Eq(RejectText{text}))));
  }

  NiceMock<TradingReplyReceiverMock> reply_receiver;
  InlineService executor;
  QuotingEngine engine{make_quoting_instrument(),
                       std::make_shared<LadderIdGenerator>(),
                       executor};
  std::vector<protocol::ExecutionReport> fills;
  std::vector<protocol::OrderPlacementReject> rejects;

 private:
  auto SetUp() -> void override {
    middleware::bind_trading_reply_channel(
        std::shared_ptr<middleware::TradingReplyReceiver>{
            std::addressof(reply_receiver), [](auto* /*pointer*/) {}});

    ON_CALL(reply_receiver, process(A<protocol::ExecutionReport>()))
        .WillByDefault(Invoke([this](protocol::ExecutionReport report) {
          fills.push_back(std::move(report));
        }));
    ON_CALL(reply_receiver, process(A<protocol::OrderPlacementReject>()))
        .WillByDefault(Invoke([this](protocol::OrderPlacementReject reject) {
          rejects.push_back(std::move(reject));
        }));
  }

  auto TearDown() -> void override {
    middleware::release_trading_reply_channel();
  }
};

TEST_F(QuotingEngineOrderExecution,
       RejectsSecondOrderOfClientAgainstSameLadder) {
  publish_ladder();
  engine.execute(make_order("CLIENT"));

  engine.execute(make_order("CLIENT"));

  ASSERT_THAT(rejects, IsRejectedAs("quote already executed by this client"));
}

TEST_F(QuotingEngineOrderExecution, FillsOrderAgainstPublishedLadder) {
  publish_ladder();

  engine.execute(make_order("CLIENT"));

  ASSERT_THAT(fills,
              ElementsAre(Field(&protocol::ExecutionReport::execution_price,
                                Optional(Eq(ExecutionPrice{9})))));
}

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::trading_system::quoting_engine::test
