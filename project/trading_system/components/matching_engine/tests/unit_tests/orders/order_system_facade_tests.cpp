#include <gmock/gmock.h>

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "common/events.hpp"
#include "common/instrument.hpp"
#include "core/domain/market_phase.hpp"
#include "core/tools/time.hpp"
#include "ih/common/data/market_data_updates.hpp"
#include "ih/orders/actions/trade_at_last_actions.hpp"
#include "ih/orders/order_system_facade.hpp"
#include "matching_engine/configuration.hpp"
#include "protocol/app/execution_report.hpp"
#include "protocol/app/order_cancellation_confirmation.hpp"
#include "protocol/app/order_cancellation_reject.hpp"
#include "protocol/app/order_cancellation_request.hpp"
#include "protocol/app/order_modification_confirmation.hpp"
#include "protocol/app/order_modification_request.hpp"
#include "protocol/app/order_placement_confirmation.hpp"
#include "protocol/app/order_placement_reject.hpp"
#include "protocol/app/order_placement_request.hpp"
#include "protocol/app/security_status.hpp"
#include "protocol/app/security_status_request.hpp"
#include "tests/mocks/auction_reference_price_provider_mock.hpp"
#include "tests/mocks/event_listener_mock.hpp"
#include "tools/matchers.hpp"
#include "tools/protocol_tools.hpp"

namespace simulator::trading_system::matching_engine::test {
namespace {

using namespace ::testing;  // NOLINT

// NOLINTBEGIN(*magic-numbers*)

struct MatchingEngineOrderSystemFacade : public Test {
  static auto make_instrument() -> Instrument {
    Instrument instrument;
    instrument.symbol = Symbol{"AAPL"};
    return instrument;
  }

  static auto make_configuration() -> Configuration {
    return {.clock = core::TzClock{"Europe/Kyiv"},
            .order_price_tick_ranges = {}};
  }

  static auto transition(TradingPhase::Option phase,
                         TradingStatus::Option status,
                         bool allow_cancels = false) -> event::PhaseTransition {
    return {
        .tz_time_point = core::tz_us{},
        .phase = Phase{
            phase, status, Phase::Settings{.allow_cancels = allow_cancels}}};
  }

  auto place_limit(Side side, OrderPrice price, OrderQuantity quantity)
      -> void {
    auto request = make_message<protocol::OrderPlacementRequest>();
    request.order_type = OrderType::Option::Limit;
    request.side = side;
    request.order_price = price;
    request.order_quantity = quantity;
    facade.process(request);
  }

  auto place_identifiable_limit(Side side,
                                const ClientOrderId& identifier,
                                OrderPrice price,
                                OrderQuantity quantity) -> void {
    auto request = make_message<protocol::OrderPlacementRequest>();
    request.order_type = OrderType::Option::Limit;
    request.side = side;
    request.order_price = price;
    request.order_quantity = quantity;
    request.client_order_id = identifier;
    facade.process(request);
  }

  auto place_market(Side side, OrderQuantity quantity) -> void {
    auto request = make_message<protocol::OrderPlacementRequest>();
    request.order_type = OrderType::Option::Market;
    request.side = side;
    request.order_quantity = quantity;
    facade.process(request);
  }

  auto place_identifiable_market(Side side,
                                 const ClientOrderId& identifier,
                                 OrderQuantity quantity) -> void {
    auto request = make_message<protocol::OrderPlacementRequest>();
    request.order_type = OrderType::Option::Market;
    request.side = side;
    request.order_quantity = quantity;
    request.client_order_id = identifier;
    facade.process(request);
  }

  auto amend(Side side,
             const OrigClientOrderId& identifier,
             OrderPrice price,
             OrderQuantity quantity) -> void {
    auto request = make_message<protocol::OrderModificationRequest>();
    request.order_type = OrderType::Option::Limit;
    request.side = side;
    request.order_price = price;
    request.order_quantity = quantity;
    request.orig_client_order_id = identifier;
    facade.process(request);
  }

  auto amend_market_to_limit(Side side,
                             const OrigClientOrderId& identifier,
                             OrderPrice price,
                             OrderQuantity quantity) -> void {
    auto request = make_message<protocol::OrderModificationRequest>();
    request.order_type = OrderType::Option::Limit;
    request.side = side;
    request.order_price = price;
    request.order_quantity = quantity;
    request.time_in_force = TimeInForce::Option::Day;
    request.orig_client_order_id = identifier;
    facade.process(request);
  }

  auto amend_to_market(Side side,
                       const OrigClientOrderId& identifier,
                       OrderQuantity quantity) -> void {
    auto request = make_message<protocol::OrderModificationRequest>();
    request.order_type = OrderType::Option::Market;
    request.side = side;
    request.order_quantity = quantity;
    request.orig_client_order_id = identifier;
    facade.process(request);
  }

  auto cancel(Side side, const OrigClientOrderId& identifier) -> void {
    auto request = make_message<protocol::OrderCancellationRequest>();
    request.side = side;
    request.orig_client_order_id = identifier;
    facade.process(request);
  }

  NiceMock<EventListenerMock> event_listener;
  NiceMock<AuctionReferencePriceProviderMock> reference_price_provider;
  OrderSystemFacade facade = OrderSystemFacade::setup(make_instrument(),
                                                      make_configuration(),
                                                      reference_price_provider,
                                                      event_listener);
};

struct MatchingEngineOrderSystemFacadeUncrossing
    : public MatchingEngineOrderSystemFacade {
  auto enter_uncrossing(bool allow_cancels) -> void {
    facade.handle(transition(TradingPhase::Option::IntradayAuction,
                             TradingStatus::Option::Halt,
                             allow_cancels));
  }
};

TEST_F(MatchingEngineOrderSystemFacadeUncrossing, RejectsOrderPlacement) {
  enter_uncrossing(/*allow_cancels=*/false);

  EXPECT_CALL(
      event_listener,
      on(IsClientNotification(VariantWith<protocol::OrderPlacementReject>(Field(
          &protocol::OrderPlacementReject::reject_text,
          Optional(Eq(RejectText{
              "orders are not allowed during the uncrossing phase"})))))));

  facade.process(make_message<protocol::OrderPlacementRequest>());
}

TEST_F(MatchingEngineOrderSystemFacadeUncrossing, RejectsOrderModification) {
  enter_uncrossing(/*allow_cancels=*/false);

  EXPECT_CALL(event_listener,
              on(IsOrderModificationReject(
                  "orders are not allowed during the uncrossing phase")));

  facade.process(make_message<protocol::OrderModificationRequest>());
}

TEST_F(MatchingEngineOrderSystemFacadeUncrossing,
       RejectsOrderCancellationEvenWhenPhaseAllowsCancels) {
  enter_uncrossing(/*allow_cancels=*/true);

  EXPECT_CALL(
      event_listener,
      on(IsClientNotification(
          VariantWith<protocol::OrderCancellationReject>(Field(
              &protocol::OrderCancellationReject::reject_text,
              Optional(Eq(RejectText{
                  "orders are not allowed during the uncrossing phase"})))))));

  facade.process(make_message<protocol::OrderCancellationRequest>());
}

struct MatchingEngineOrderSystemFacadeMarketAmendment
    : public MatchingEngineOrderSystemFacade {
  MatchingEngineOrderSystemFacadeMarketAmendment() {
    EXPECT_CALL(event_listener, on(_)).Times(AnyNumber());
  }

  static auto market_modification() -> protocol::OrderModificationRequest {
    auto request = make_message<protocol::OrderModificationRequest>();
    request.order_type = OrderType::Option::Market;
    request.side = Side::Option::Buy;
    request.order_quantity = OrderQuantity{100};
    request.venue_order_id = VenueOrderId{"1"};
    return request;
  }

  static auto market_modification_of(OrigClientOrderId identifier)
      -> protocol::OrderModificationRequest {
    auto request = make_message<protocol::OrderModificationRequest>();
    request.order_type = OrderType::Option::Market;
    request.side = Side::Option::Buy;
    request.order_quantity = OrderQuantity{100};
    request.orig_client_order_id = std::move(identifier);
    return request;
  }
};

TEST_F(MatchingEngineOrderSystemFacadeMarketAmendment,
       RejectsMarketModificationOfUnknownOrderOutsideAuctionAsOrderNotFound) {
  facade.handle(
      transition(TradingPhase::Option::Open, TradingStatus::Option::Resume));

  EXPECT_CALL(event_listener, on(IsOrderModificationReject("order not found")));

  facade.process(market_modification());
}

TEST_F(MatchingEngineOrderSystemFacadeMarketAmendment,
       ExecutesLimitOrderAmendedToMarketOutsideAuction) {
  facade.handle(
      transition(TradingPhase::Option::Open, TradingStatus::Option::Resume));
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_identifiable_limit(Side::Option::Buy,
                           ClientOrderId{"bid"},
                           OrderPrice{90},
                           OrderQuantity{100});

  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<Trade>(
                  Field(&Trade::trade_price, Eq(Price{100}))))));

  facade.process(market_modification_of(OrigClientOrderId{"bid"}));
}

TEST_F(MatchingEngineOrderSystemFacadeMarketAmendment,
       RestsLimitOrderAmendedToMarketDuringCall) {
  facade.handle(transition(TradingPhase::Option::OpeningAuction,
                           TradingStatus::Option::Resume));
  place_identifiable_limit(Side::Option::Buy,
                           ClientOrderId{"bid"},
                           OrderPrice{90},
                           OrderQuantity{100});

  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<OrderAdded>(AllOf(
                  Field(&OrderAdded::order_type, Eq(OrderType::Option::Market)),
                  Field(&OrderAdded::order_price, Eq(std::nullopt)))))));

  facade.process(market_modification_of(OrigClientOrderId{"bid"}));
}

struct MatchingEngineOrderSystemFacadePlacementRouting
    : public MatchingEngineOrderSystemFacade {
  MatchingEngineOrderSystemFacadePlacementRouting() {
    EXPECT_CALL(event_listener, on(_)).Times(AnyNumber());
  }

  static auto limit_placement(Side side,
                              OrderPrice price,
                              OrderQuantity quantity)
      -> protocol::OrderPlacementRequest {
    auto request = make_message<protocol::OrderPlacementRequest>();
    request.order_type = OrderType::Option::Limit;
    request.side = side;
    request.order_price = price;
    request.order_quantity = quantity;
    return request;
  }
};

TEST_F(MatchingEngineOrderSystemFacadePlacementRouting,
       RestsCrossingLimitOrdersWithoutTradingDuringAuctionCall) {
  facade.handle(transition(TradingPhase::Option::OpeningAuction,
                           TradingStatus::Option::Resume));

  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<Trade>(_))))
      .Times(0);

  facade.process(
      limit_placement(Side::Option::Sell, OrderPrice{40}, OrderQuantity{100}));
  facade.process(
      limit_placement(Side::Option::Buy, OrderPrice{50}, OrderQuantity{100}));
}

TEST_F(MatchingEngineOrderSystemFacadePlacementRouting,
       CrossesPlacedLimitOrdersOutsideAuctionCall) {
  facade.handle(
      transition(TradingPhase::Option::Open, TradingStatus::Option::Resume));

  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<Trade>(_))))
      .Times(AtLeast(1));

  facade.process(
      limit_placement(Side::Option::Sell, OrderPrice{40}, OrderQuantity{100}));
  facade.process(
      limit_placement(Side::Option::Buy, OrderPrice{50}, OrderQuantity{100}));
}

TEST_F(MatchingEngineOrderSystemFacadePlacementRouting,
       StampsTradesWithOngoingOpenPhase) {
  facade.handle(
      transition(TradingPhase::Option::Open, TradingStatus::Option::Resume));

  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<Trade>(
                  Field(&Trade::market_phase, Eq(MarketPhase::open()))))));

  facade.process(
      limit_placement(Side::Option::Sell, OrderPrice{40}, OrderQuantity{100}));
  facade.process(
      limit_placement(Side::Option::Buy, OrderPrice{50}, OrderQuantity{100}));
}

struct MatchingEngineOrderSystemFacadeAuctionUncross
    : public MatchingEngineOrderSystemFacade {
  MatchingEngineOrderSystemFacadeAuctionUncross() {
    EXPECT_CALL(event_listener, on(_)).Times(AnyNumber());
  }

  auto enter_call() -> PhaseTransitionOutcome {
    return facade.handle(transition(TradingPhase::Option::OpeningAuction,
                                    TradingStatus::Option::Resume));
  }

  auto enter_uncrossing() -> PhaseTransitionOutcome {
    return facade.handle(transition(TradingPhase::Option::OpeningAuction,
                                    TradingStatus::Option::Halt));
  }

  auto subscribe_to_security_status() -> void {
    auto request = make_message<protocol::SecurityStatusRequest>();
    request.request_id = SecurityStatusReqId{"status-request"};
    request.request_type = MdSubscriptionRequestType::Option::Subscribe;
    facade.process(request);
  }
};

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       UncrossesRestingBookOnCallToUncrossingTransition) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{110}, OrderQuantity{100});

  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<Trade>(_))))
      .Times(AtLeast(1));

  enter_uncrossing();
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       DoesNotReUncrossOnRedeliveredUncrossingTransition) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{5});
  place_limit(Side::Option::Sell, OrderPrice{108}, OrderQuantity{5});
  place_limit(Side::Option::Buy, OrderPrice{110}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{109}, OrderQuantity{100});
  enter_uncrossing();

  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<Trade>(_))))
      .Times(0);

  EXPECT_EQ(enter_uncrossing(), PhaseTransitionOutcome::Regular);
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       FlushesHaltStatusReportToClientsBeforeUncrossTrades) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{110}, OrderQuantity{100});
  subscribe_to_security_status();

  InSequence sequence;
  EXPECT_CALL(event_listener,
              on(IsClientNotification(VariantWith<protocol::SecurityStatus>(
                  Field(&protocol::SecurityStatus::trading_status,
                        Optional(Eq(TradingStatus::Option::Halt)))))));
  EXPECT_CALL(event_listener, on(IsClientNotificationFlush()));
  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<Trade>(_))))
      .Times(AtLeast(1));

  enter_uncrossing();
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       FlushesClientNotificationsEvenWhenNoOrdersCross) {
  enter_call();
  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{100});

  EXPECT_CALL(event_listener, on(IsClientNotificationFlush()));

  enter_uncrossing();
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       DoesNotReFlushOnRedeliveredUncrossingTransition) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{110}, OrderQuantity{100});
  enter_uncrossing();

  EXPECT_CALL(event_listener, on(IsClientNotificationFlush())).Times(0);

  enter_uncrossing();
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       SignalsUncrossWhenOrdersCross) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{110}, OrderQuantity{100});

  EXPECT_EQ(enter_uncrossing(), PhaseTransitionOutcome::AuctionUncross);
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       SignalsUncrossEvenWhenNoOrdersCross) {
  enter_call();
  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{100});

  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<Trade>(_))))
      .Times(0);

  EXPECT_EQ(enter_uncrossing(), PhaseTransitionOutcome::AuctionUncross);
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       DoesNotSignalUncrossOnAuctionCallEntry) {
  EXPECT_EQ(enter_call(), PhaseTransitionOutcome::Regular);
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       DoesNotSignalUncrossOnClosedPhaseTransition) {
  const auto outcome = facade.handle(
      transition(TradingPhase::Option::Closed, TradingStatus::Option::Halt));

  EXPECT_EQ(outcome, PhaseTransitionOutcome::Regular);
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       DoesNotCarryAuctionResultOverIntoNewAuctionCallSession) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{150});
  // Fully fills the sell order, leaving 50 of the buy order resting.
  enter_uncrossing();

  enter_call();
  // Alone with the 50 resting from the prior session, this crosses for 30 -
  // only a calculator still carrying the prior session's cumulative 150/100
  // buy/sell quantities would report anything larger.
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{30});

  EXPECT_CALL(
      event_listener,
      on(IsOrderBookNotification(VariantWith<AuctionFinalPriceUpdate>(
          Field(&AuctionFinalPriceUpdate::clearing_value,
                Optional(Field(&TradeResult::quantity, Eq(Quantity{30}))))))));

  enter_uncrossing();
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       UncrossReflectsOrderAmendedDuringCall) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{60});
  place_identifiable_limit(Side::Option::Buy,
                           ClientOrderId{"bid"},
                           OrderPrice{110},
                           OrderQuantity{100});

  // Reducing the buy side to 50 (same price) must lower the clearing
  // quantity/price accordingly (50@100, not the pre-amendment 60@110) - the
  // real cross would still execute the real resting 50 either way, so this
  // can only be observed through the reported clearing values.
  amend(Side::Option::Buy,
        OrigClientOrderId{"bid"},
        OrderPrice{110},
        OrderQuantity{50});

  EXPECT_CALL(
      event_listener,
      on(IsOrderBookNotification(VariantWith<AuctionFinalPriceUpdate>(Field(
          &AuctionFinalPriceUpdate::clearing_value,
          Optional(AllOf(Field(&TradeResult::price, Eq(Price{100})),
                         Field(&TradeResult::quantity, Eq(Quantity{50})))))))));

  enter_uncrossing();
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       UncrossReflectsOrderCancelledDuringCall) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{60});
  place_identifiable_limit(Side::Option::Sell,
                           ClientOrderId{"ask"},
                           OrderPrice{100},
                           OrderQuantity{40});
  place_limit(Side::Option::Buy, OrderPrice{110}, OrderQuantity{100});

  // Cancelling the sell side down to 60 must be reflected in the clearing
  // quantity (60, not the pre-cancellation 100) - the actual cross would still
  // execute the real resting 60 either way, so this can only be observed
  // through the reported clearing quantity, not through trade presence.
  cancel(Side::Option::Sell, OrigClientOrderId{"ask"});

  EXPECT_CALL(
      event_listener,
      on(IsOrderBookNotification(VariantWith<AuctionFinalPriceUpdate>(
          Field(&AuctionFinalPriceUpdate::clearing_value,
                Optional(Field(&TradeResult::quantity, Eq(Quantity{60}))))))));

  enter_uncrossing();
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       CrossesLimitOrderAmendedToMarketDuringCallAsMarketOrder) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{50});
  place_identifiable_limit(Side::Option::Buy,
                           ClientOrderId{"bid"},
                           OrderPrice{90},
                           OrderQuantity{50});
  amend_to_market(
      Side::Option::Buy, OrigClientOrderId{"bid"}, OrderQuantity{50});

  EXPECT_CALL(event_listener,
              on(IsClientNotification(VariantWith<protocol::ExecutionReport>(
                  AllOf(Field(&protocol::ExecutionReport::order_type,
                              Optional(Eq(OrderType::Option::Market))),
                        Field(&protocol::ExecutionReport::execution_price,
                              Optional(Eq(ExecutionPrice{100}))),
                        Field(&protocol::ExecutionReport::order_status,
                              Optional(Eq(OrderStatus::Option::Filled))))))));

  enter_uncrossing();
}

TEST_F(MatchingEngineOrderSystemFacadeAuctionUncross,
       IncludesMarketOrderQuantityPlacedDuringCallInClearingQuantity) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{50});
  place_market(Side::Option::Buy, OrderQuantity{30});

  EXPECT_CALL(
      event_listener,
      on(IsOrderBookNotification(VariantWith<AuctionFinalPriceUpdate>(
          Field(&AuctionFinalPriceUpdate::clearing_value,
                Optional(Field(&TradeResult::quantity, Eq(Quantity{80}))))))));

  enter_uncrossing();
}

struct MatchingEngineOrderSystemFacadeEarlyPrice
    : public MatchingEngineOrderSystemFacade {
  MatchingEngineOrderSystemFacadeEarlyPrice() {
    EXPECT_CALL(event_listener, on(_)).Times(AnyNumber());
  }

  auto enter_call() -> void {
    facade.handle(transition(TradingPhase::Option::OpeningAuction,
                             TradingStatus::Option::Resume));
  }

  auto enter_uncrossing() -> void {
    facade.handle(transition(TradingPhase::Option::OpeningAuction,
                             TradingStatus::Option::Halt));
  }

  auto place_crossed_book() -> void {
    place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
    place_limit(Side::Option::Buy, OrderPrice{110}, OrderQuantity{100});
  }

  auto tick_after(std::chrono::seconds elapsed) -> void {
    facade.handle(event::Tick{.sys_tick_time = epoch_ + elapsed,
                              .tz_tick_time = core::tz_us{}});
  }

  static auto PublishesEarly(Price price, Quantity quantity) {
    return IsOrderBookNotification(VariantWith<EarlyPriceUpdate>(
        Field(&EarlyPriceUpdate::early_value,
              Optional(AllOf(Field(&TradeResult::price, Eq(price)),
                             Field(&TradeResult::quantity, Eq(quantity)))))));
  }

  static auto ClearsEarlyPrice() {
    return IsOrderBookNotification(VariantWith<EarlyPriceUpdate>(
        Field(&EarlyPriceUpdate::early_value, Eq(std::nullopt))));
  }

  static auto EmitsAnyEarlyUpdate() {
    return IsOrderBookNotification(VariantWith<EarlyPriceUpdate>(_));
  }

  core::sys_us epoch_;
};

TEST_F(MatchingEngineOrderSystemFacadeEarlyPrice,
       PublishesEarlyPriceAndVolumeOnThirtySecondTimerWhileCrossed) {
  enter_call();
  place_crossed_book();

  EXPECT_CALL(event_listener, on(PublishesEarly(Price{100}, Quantity{100})));

  tick_after(std::chrono::seconds{0});
  tick_after(std::chrono::seconds{30});
}

TEST_F(MatchingEngineOrderSystemFacadeEarlyPrice,
       ClearsEarlyPriceWhenEnteringUncrossing) {
  enter_call();
  place_crossed_book();

  EXPECT_CALL(event_listener, on(ClearsEarlyPrice()));

  enter_uncrossing();
}

TEST_F(MatchingEngineOrderSystemFacadeEarlyPrice,
       KeepsLastKnownEarlyPriceWhenBookDecrossesMidCall) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_identifiable_limit(Side::Option::Buy,
                           ClientOrderId{"bid"},
                           OrderPrice{110},
                           OrderQuantity{100});

  tick_after(std::chrono::seconds{0});
  tick_after(std::chrono::seconds{30});

  cancel(Side::Option::Buy, OrigClientOrderId{"bid"});

  EXPECT_CALL(event_listener, on(EmitsAnyEarlyUpdate())).Times(0);

  tick_after(std::chrono::seconds{60});
}

struct MatchingEngineOrderSystemFacadeReferencePrice
    : public MatchingEngineOrderSystemFacade {
  MatchingEngineOrderSystemFacadeReferencePrice() {
    EXPECT_CALL(event_listener, on(_)).Times(AnyNumber());
  }

  auto enter_call(TradingPhase::Option phase) -> void {
    facade.handle(transition(phase, TradingStatus::Option::Resume));
  }

  static auto PublishesIndicativePrice(Price price) {
    return IsOrderBookNotification(VariantWith<AuctionIndicativeUpdate>(Field(
        &AuctionIndicativeUpdate::price_qty,
        Optional(Field(&AuctionIndicativeUpdate::IndicativePriceQuantity::price,
                       Optional(Eq(price)))))));
  }
};

TEST_F(MatchingEngineOrderSystemFacadeReferencePrice,
       UsesClosingPriceAsReferenceForOpeningAuction) {
  EXPECT_CALL(reference_price_provider, closing_price());

  enter_call(TradingPhase::Option::OpeningAuction);
}

TEST_F(MatchingEngineOrderSystemFacadeReferencePrice,
       UsesLastOpenPhaseTradeAsReferenceForClosingAuction) {
  EXPECT_CALL(reference_price_provider, last_open_phase_traded_price());

  enter_call(TradingPhase::Option::ClosingAuction);
}

TEST_F(MatchingEngineOrderSystemFacadeReferencePrice,
       UsesLastOpenPhaseTradeAsReferenceForIntradayAuction) {
  EXPECT_CALL(reference_price_provider, last_open_phase_traded_price());

  enter_call(TradingPhase::Option::IntradayAuction);
}

TEST_F(MatchingEngineOrderSystemFacadeReferencePrice,
       UsesLastOpenPhaseTradeAsReferenceForUnscheduledIntradayAuction) {
  EXPECT_CALL(reference_price_provider, last_open_phase_traded_price());

  enter_call(TradingPhase::Option::UnscheduledIntradayAuction);
}

TEST_F(MatchingEngineOrderSystemFacadeReferencePrice,
       FeedsResolvedReferencePriceToAuctionPriceCalculator) {
  ON_CALL(reference_price_provider, closing_price())
      .WillByDefault(Return(Price{110}));
  enter_call(TradingPhase::Option::OpeningAuction);
  place_limit(Side::Option::Buy, OrderPrice{110}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{50});
  place_limit(Side::Option::Sell, OrderPrice{110}, OrderQuantity{50});

  // Both 100 and 110 clear 100 with opposite imbalances of the same size, so
  // only a calculator that received the reference price picks 110 over the
  // lower candidate it falls back to otherwise.
  EXPECT_CALL(event_listener, on(PublishesIndicativePrice(Price{110})));

  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
}

struct MatchingEngineOrderSystemFacadeIndicativePrice
    : public MatchingEngineOrderSystemFacade {
  MatchingEngineOrderSystemFacadeIndicativePrice() {
    EXPECT_CALL(event_listener, on(_)).Times(AnyNumber());
  }

  auto enter_call(TradingPhase::Option phase =
                      TradingPhase::Option::OpeningAuction) -> void {
    facade.handle(transition(phase, TradingStatus::Option::Resume));
  }

  auto enter_uncrossing() -> void {
    facade.handle(transition(TradingPhase::Option::OpeningAuction,
                             TradingStatus::Option::Halt));
  }

  static auto PublishesIndicative(Price price, Quantity quantity) {
    using PriceQuantity = AuctionIndicativeUpdate::IndicativePriceQuantity;
    return IsOrderBookNotification(VariantWith<AuctionIndicativeUpdate>(
        Field(&AuctionIndicativeUpdate::price_qty,
              Optional(AllOf(Field(&PriceQuantity::price, Optional(Eq(price))),
                             Field(&PriceQuantity::quantity, Eq(quantity)))))));
  }

  static auto PublishesImbalance(Quantity size, TradeCondition side) {
    using Imbalance = AuctionIndicativeUpdate::Imbalance;
    return IsOrderBookNotification(VariantWith<AuctionIndicativeUpdate>(
        Field(&AuctionIndicativeUpdate::imbalance,
              Optional(AllOf(Field(&Imbalance::size, Eq(size)),
                             Field(&Imbalance::side, Eq(side)))))));
  }

  static auto PublishesNoIndicativePrice() {
    using PriceQuantity = AuctionIndicativeUpdate::IndicativePriceQuantity;
    return IsOrderBookNotification(VariantWith<AuctionIndicativeUpdate>(AllOf(
        Field(
            &AuctionIndicativeUpdate::price_qty,
            Optional(AllOf(Field(&PriceQuantity::price, Eq(std::nullopt)),
                           Field(&PriceQuantity::quantity, Eq(Quantity{0}))))),
        Field(&AuctionIndicativeUpdate::imbalance, Eq(std::nullopt)))));
  }

  static auto ClearsIndicativeValues() {
    return IsOrderBookNotification(VariantWith<AuctionIndicativeUpdate>(
        AllOf(Field(&AuctionIndicativeUpdate::price_qty, Eq(std::nullopt)),
              Field(&AuctionIndicativeUpdate::imbalance, Eq(std::nullopt)))));
  }

  static auto PublishesIndicativeForPhase(TradingPhase phase) {
    return IsOrderBookNotification(VariantWith<AuctionIndicativeUpdate>(
        Field(&AuctionIndicativeUpdate::auction_phase, Eq(phase))));
  }
};

TEST_F(MatchingEngineOrderSystemFacadeIndicativePrice,
       PublishesIndicativePriceAndQuantityOnPlacementDuringCall) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});

  EXPECT_CALL(event_listener,
              on(PublishesIndicative(Price{100}, Quantity{100})));

  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{150});
}

TEST_F(MatchingEngineOrderSystemFacadeIndicativePrice,
       PublishesIndicativeQuantityIncludingMarketOrdersPlacedDuringCall) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{50});

  EXPECT_CALL(event_listener,
              on(PublishesIndicative(Price{100}, Quantity{80})));

  place_market(Side::Option::Buy, OrderQuantity{30});
}

TEST_F(MatchingEngineOrderSystemFacadeIndicativePrice,
       PublishesIndicativeQuantityOnAmendmentDuringCall) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_identifiable_limit(Side::Option::Buy,
                           ClientOrderId{"bid"},
                           OrderPrice{100},
                           OrderQuantity{150});

  EXPECT_CALL(event_listener,
              on(PublishesIndicative(Price{100}, Quantity{60})));

  amend(Side::Option::Buy,
        OrigClientOrderId{"bid"},
        OrderPrice{100},
        OrderQuantity{60});
}

TEST_F(MatchingEngineOrderSystemFacadeIndicativePrice,
       PublishesIndicativePriceAndQuantityOnAmendmentToMarketDuringCall) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{50});
  place_limit(Side::Option::Sell, OrderPrice{105}, OrderQuantity{50});
  place_limit(Side::Option::Buy, OrderPrice{105}, OrderQuantity{50});
  place_identifiable_limit(Side::Option::Buy,
                           ClientOrderId{"bid"},
                           OrderPrice{95},
                           OrderQuantity{50});

  EXPECT_CALL(event_listener,
              on(PublishesIndicative(Price{105}, Quantity{100})));

  amend_to_market(
      Side::Option::Buy, OrigClientOrderId{"bid"}, OrderQuantity{50});
}

TEST_F(MatchingEngineOrderSystemFacadeIndicativePrice,
       PublishesIndicativePriceAndQuantityOnAmendmentToLimitDuringCall) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{50});
  place_limit(Side::Option::Sell, OrderPrice{105}, OrderQuantity{50});
  place_limit(Side::Option::Buy, OrderPrice{105}, OrderQuantity{50});
  place_identifiable_market(
      Side::Option::Buy, ClientOrderId{"bid"}, OrderQuantity{50});

  EXPECT_CALL(event_listener,
              on(PublishesIndicative(Price{100}, Quantity{50})));

  amend_market_to_limit(Side::Option::Buy,
                        OrigClientOrderId{"bid"},
                        OrderPrice{95},
                        OrderQuantity{50});
}

TEST_F(MatchingEngineOrderSystemFacadeIndicativePrice,
       PublishesIndicativeQuantityOnCancellationDuringCall) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{40});
  place_identifiable_limit(Side::Option::Buy,
                           ClientOrderId{"bid"},
                           OrderPrice{100},
                           OrderQuantity{100});

  EXPECT_CALL(event_listener,
              on(PublishesIndicative(Price{100}, Quantity{40})));

  cancel(Side::Option::Buy, OrigClientOrderId{"bid"});
}

TEST_F(MatchingEngineOrderSystemFacadeIndicativePrice,
       PublishesImbalanceSizeAndSideWhenBuySideIsLarger) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});

  EXPECT_CALL(event_listener,
              on(PublishesImbalance(
                  Quantity{50}, TradeCondition::Option::ImbalanceMoreBuyers)));

  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{150});
}

TEST_F(MatchingEngineOrderSystemFacadeIndicativePrice,
       PublishesImbalanceSizeAndSideWhenSellSideIsLarger) {
  enter_call();
  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{100});

  EXPECT_CALL(event_listener,
              on(PublishesImbalance(
                  Quantity{50}, TradeCondition::Option::ImbalanceMoreSellers)));

  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{150});
}

TEST_F(MatchingEngineOrderSystemFacadeIndicativePrice,
       PublishesZeroQuantityWithoutPriceAndImbalanceWhenBookDoesNotCross) {
  enter_call();

  EXPECT_CALL(event_listener, on(PublishesNoIndicativePrice()));

  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{100});
}

TEST_F(MatchingEngineOrderSystemFacadeIndicativePrice,
       ReportsOngoingAuctionPhaseInIndicativeUpdate) {
  enter_call(TradingPhase::Option::ClosingAuction);

  EXPECT_CALL(event_listener,
              on(PublishesIndicativeForPhase(
                  TradingPhase{TradingPhase::Option::ClosingAuction})));

  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{100});
}

TEST_F(MatchingEngineOrderSystemFacadeIndicativePrice,
       ClearsIndicativeValuesWhenEnteringUncrossing) {
  enter_call();
  place_limit(Side::Option::Sell, OrderPrice{100}, OrderQuantity{100});
  place_limit(Side::Option::Buy, OrderPrice{100}, OrderQuantity{150});

  EXPECT_CALL(event_listener, on(ClearsIndicativeValues()));

  enter_uncrossing();
}

struct MatchingEngineOrderSystemFacadeTradeAtLast
    : public MatchingEngineOrderSystemFacade {
  MatchingEngineOrderSystemFacadeTradeAtLast() {
    EXPECT_CALL(event_listener, on(_)).Times(AnyNumber());
    ON_CALL(reference_price_provider, closing_price())
        .WillByDefault(Return(ClosingPrice));
  }

  constexpr static Price ClosingPrice{100};
  constexpr static MarketPhase TradeAtLastPhase{
      TradingPhase::Option::PostTrading, TradingStatus::Option::Resume};

  auto enter_trade_at_last() -> void {
    facade.handle(transition(TradingPhase::Option::PostTrading,
                             TradingStatus::Option::Resume));
  }

  auto enter_open() -> void {
    facade.handle(
        transition(TradingPhase::Option::Open, TradingStatus::Option::Resume));
  }

  auto place_at_closing_price(Side side) -> void {
    place_limit(side, OrderPrice{ClosingPrice.value()}, OrderQuantity{100});
  }

  auto place_with_time_in_force(TimeInForce time_in_force) -> void {
    auto request = make_message<protocol::OrderPlacementRequest>();
    request.order_type = OrderType::Option::Limit;
    request.side = Side::Option::Buy;
    request.order_price = OrderPrice{ClosingPrice.value()};
    request.order_quantity = OrderQuantity{100};
    request.time_in_force = time_in_force;
    facade.process(request);
  }

  auto place_without_price() -> void {
    auto request = make_message<protocol::OrderPlacementRequest>();
    request.order_type = OrderType::Option::Limit;
    request.side = Side::Option::Buy;
    request.order_quantity = OrderQuantity{100};
    facade.process(request);
  }

  auto place_identifiable_at_closing_price(Side side,
                                           const ClientOrderId& identifier)
      -> void {
    place_identifiable_limit(
        side, identifier, OrderPrice{ClosingPrice.value()}, OrderQuantity{100});
  }

  auto amend_at_closing_price(const OrigClientOrderId& identifier,
                              OrderQuantity quantity) -> void {
    amend(Side::Option::Buy,
          identifier,
          OrderPrice{ClosingPrice.value()},
          quantity);
  }

  auto amend_market(const OrigClientOrderId& identifier) -> void {
    auto request = make_message<protocol::OrderModificationRequest>();
    request.order_type = OrderType::Option::Market;
    request.side = Side::Option::Buy;
    request.order_quantity = OrderQuantity{100};
    request.orig_client_order_id = identifier;
    facade.process(request);
  }

  static auto RejectedWith(std::string_view reason) {
    return IsClientNotification(VariantWith<protocol::OrderPlacementReject>(
        Field(&protocol::OrderPlacementReject::reject_text,
              Optional(Eq(RejectText{std::string{reason}})))));
  }

  static auto CancellationRejectedWith(std::string_view reason) {
    return IsClientNotification(VariantWith<protocol::OrderCancellationReject>(
        Field(&protocol::OrderCancellationReject::reject_text,
              Optional(Eq(RejectText{std::string{reason}})))));
  }
};

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast, RejectsMarketOrder) {
  enter_trade_at_last();

  EXPECT_CALL(event_listener,
              on(RejectedWith(trade_at_last::LimitOrdersOnlyReject)));

  place_market(Side::Option::Buy, OrderQuantity{100});
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       RejectsImmediateOrCancelOrder) {
  enter_trade_at_last();

  EXPECT_CALL(event_listener,
              on(RejectedWith(trade_at_last::DayOrdersOnlyReject)));

  place_with_time_in_force(TimeInForce::Option::ImmediateOrCancel);
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       RejectsOrderPricedAwayFromClosingPrice) {
  enter_trade_at_last();

  EXPECT_CALL(event_listener,
              on(RejectedWith(trade_at_last::PriceNotAtClosingPriceReject)));

  place_limit(Side::Option::Buy, OrderPrice{101}, OrderQuantity{100});
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       RejectsOrderWhenNoClosingPriceIsAvailable) {
  ON_CALL(reference_price_provider, closing_price())
      .WillByDefault(Return(std::nullopt));
  enter_trade_at_last();

  EXPECT_CALL(event_listener,
              on(RejectedWith(trade_at_last::ClosingPriceUnavailableReject)));

  place_at_closing_price(Side::Option::Buy);
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       RejectsOrderWithoutPriceWithGenericReason) {
  enter_trade_at_last();

  EXPECT_CALL(event_listener, on(RejectedWith("order price missing")));

  place_without_price();
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       RejectsOrderWhileTradeAtLastPhaseIsHalted) {
  facade.handle(transition(TradingPhase::Option::PostTrading,
                           TradingStatus::Option::Halt));

  EXPECT_CALL(event_listener,
              on(RejectedWith(
                  "request cannot be processed during halted trading status")));

  place_at_closing_price(Side::Option::Buy);
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       AcceptsDayLimitOrderAtClosingPrice) {
  enter_trade_at_last();

  EXPECT_CALL(
      event_listener,
      on(IsClientNotification(VariantWith<protocol::OrderPlacementReject>(_))))
      .Times(0);
  EXPECT_CALL(event_listener,
              on(IsClientNotification(
                  VariantWith<protocol::OrderPlacementConfirmation>(_))));

  place_at_closing_price(Side::Option::Buy);
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       DoesNotCrossTradeAtLastOrdersWithOrdersRestingFromOpenPhase) {
  enter_open();
  place_at_closing_price(Side::Option::Sell);
  enter_trade_at_last();

  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<Trade>(_))))
      .Times(0);

  place_at_closing_price(Side::Option::Buy);
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       StampsTradesWithTradeAtLastPhase) {
  enter_trade_at_last();
  place_at_closing_price(Side::Option::Sell);

  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<Trade>(
                  Field(&Trade::market_phase, Eq(TradeAtLastPhase))))));

  place_at_closing_price(Side::Option::Buy);
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       RejectsAmendmentOfOrderPlacedBeforePhase) {
  enter_open();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});
  enter_trade_at_last();

  EXPECT_CALL(event_listener, on(IsOrderModificationReject("order not found")));

  amend_at_closing_price(OrigClientOrderId{"bid"}, OrderQuantity{50});
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       RejectsAmendmentPricedAwayFromClosingPrice) {
  enter_trade_at_last();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});

  EXPECT_CALL(event_listener,
              on(IsOrderModificationReject(
                  trade_at_last::PriceNotAtClosingPriceReject)));

  amend(Side::Option::Buy,
        OrigClientOrderId{"bid"},
        OrderPrice{101},
        OrderQuantity{50});
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       RejectsAmendmentToMarketOfUnknownOrderAsOrderNotFound) {
  enter_trade_at_last();

  EXPECT_CALL(event_listener, on(IsOrderModificationReject("order not found")));

  amend_market(OrigClientOrderId{"bid"});
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       RejectsAmendmentToMarketOfTradeAtLastOrder) {
  enter_trade_at_last();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});

  EXPECT_CALL(
      event_listener,
      on(IsOrderModificationReject(trade_at_last::LimitOrdersOnlyReject)));

  amend_market(OrigClientOrderId{"bid"});
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast, AmendsTradeAtLastOrder) {
  enter_trade_at_last();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});

  EXPECT_CALL(event_listener,
              on(IsClientNotification(
                  VariantWith<protocol::OrderModificationConfirmation>(_))));

  amend_at_closing_price(OrigClientOrderId{"bid"}, OrderQuantity{50});
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       RejectsCancellationOfOrderPlacedBeforePhase) {
  enter_open();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});
  enter_trade_at_last();

  EXPECT_CALL(event_listener, on(CancellationRejectedWith("order not found")));

  cancel(Side::Option::Buy, OrigClientOrderId{"bid"});
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast, CancelsTradeAtLastOrder) {
  enter_trade_at_last();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});

  EXPECT_CALL(event_listener,
              on(IsClientNotification(
                  VariantWith<protocol::OrderCancellationConfirmation>(_))));

  cancel(Side::Option::Buy, OrigClientOrderId{"bid"});
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       CancelsTradeAtLastOrderWhileHaltedWhenCancelsAreAllowed) {
  enter_trade_at_last();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});
  facade.handle(transition(TradingPhase::Option::PostTrading,
                           TradingStatus::Option::Halt,
                           /*allow_cancels=*/true));

  EXPECT_CALL(event_listener,
              on(IsClientNotification(
                  VariantWith<protocol::OrderCancellationConfirmation>(_))));

  cancel(Side::Option::Buy, OrigClientOrderId{"bid"});
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLast,
       CancelsOrderPlacedBeforePhaseOncePhaseEnds) {
  enter_open();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});
  enter_trade_at_last();
  enter_open();

  EXPECT_CALL(event_listener,
              on(IsClientNotification(
                  VariantWith<protocol::OrderCancellationConfirmation>(_))));

  cancel(Side::Option::Buy, OrigClientOrderId{"bid"});
}

struct MatchingEngineOrderSystemFacadeTradeAtLastExpiry
    : public MatchingEngineOrderSystemFacadeTradeAtLast {
  auto enter_closed() -> void {
    facade.handle(
        transition(TradingPhase::Option::Closed, TradingStatus::Option::Halt));
  }

  auto halt_trade_at_last() -> void {
    facade.handle(transition(TradingPhase::Option::PostTrading,
                             TradingStatus::Option::Halt));
  }

  static auto CancellationConfirmationFor(ClientOrderId identifier) {
    return IsClientNotification(
        VariantWith<protocol::OrderCancellationConfirmation>(
            Field(&protocol::OrderCancellationConfirmation::client_order_id,
                  Optional(Eq(std::move(identifier))))));
  }

  static auto AnyCancellationConfirmation() {
    return IsClientNotification(
        VariantWith<protocol::OrderCancellationConfirmation>(_));
  }
};

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLastExpiry,
       DoesNotExpireOrdersOnRedeliveredTradeAtLastTransition) {
  enter_trade_at_last();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});

  EXPECT_CALL(event_listener, on(AnyCancellationConfirmation())).Times(0);

  enter_trade_at_last();
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLastExpiry,
       DoesNotExpireOrdersWhenTradeAtLastPhaseBecomesHalted) {
  enter_trade_at_last();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});

  EXPECT_CALL(event_listener, on(AnyCancellationConfirmation())).Times(0);

  halt_trade_at_last();
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLastExpiry,
       ExpiresRestingDayOrdersOfRegularBookOnClosedTransitionAsWell) {
  enter_open();
  place_identifiable_at_closing_price(Side::Option::Buy,
                                      ClientOrderId{"regular"});
  enter_trade_at_last();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});

  EXPECT_CALL(event_listener,
              on(CancellationConfirmationFor(ClientOrderId{"bid"})));
  EXPECT_CALL(event_listener,
              on(CancellationConfirmationFor(ClientOrderId{"regular"})));

  enter_closed();
}

TEST_F(MatchingEngineOrderSystemFacadeTradeAtLastExpiry,
       LeavesNoOrdersBehindForNextTradeAtLastPhase) {
  enter_trade_at_last();
  place_at_closing_price(Side::Option::Buy);
  enter_open();
  enter_trade_at_last();

  EXPECT_CALL(event_listener,
              on(IsOrderBookNotification(VariantWith<Trade>(_))))
      .Times(0);

  place_at_closing_price(Side::Option::Sell);
}

struct MatchingEngineOrderSystemFacadeTradeAtLastNextPhase
    : public MatchingEngineOrderSystemFacadeTradeAtLastExpiry,
      public WithParamInterface<
          std::pair<TradingPhase::Option, TradingStatus::Option>> {};

TEST_P(MatchingEngineOrderSystemFacadeTradeAtLastNextPhase,
       ExpiresRemainingOrdersWhateverPhaseFollows) {
  enter_trade_at_last();
  place_identifiable_at_closing_price(Side::Option::Buy, ClientOrderId{"bid"});

  EXPECT_CALL(event_listener,
              on(CancellationConfirmationFor(ClientOrderId{"bid"})));

  facade.handle(transition(GetParam().first, GetParam().second));
}

INSTANTIATE_TEST_SUITE_P(
    NextPhase,
    MatchingEngineOrderSystemFacadeTradeAtLastNextPhase,
    Values(std::make_pair(TradingPhase::Option::Closed,
                          TradingStatus::Option::Halt),
           std::make_pair(TradingPhase::Option::Open,
                          TradingStatus::Option::Resume),
           std::make_pair(TradingPhase::Option::ClosingAuction,
                          TradingStatus::Option::Resume)));

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::trading_system::matching_engine::test
