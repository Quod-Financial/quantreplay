#include <gmock/gmock.h>

#include <chrono>
#include <vector>

#include "core/tools/time.hpp"
#include "ih/tick_event_factory.hpp"
#include "ih/trading_phase_controller.hpp"

namespace simulator::trading_system::ies::test {
namespace {

using namespace ::testing;  // NOLINT
using namespace std::chrono_literals;

struct TradingSystemIesTradingPhaseController : public Test {
  std::optional<Phase> phase;

  auto tick(auto time) -> void {
    auto event_tick = event_factory_.create_tick_event(core::sys_us(time));
    controller_.update(event_tick);
  }

  auto schedule(PhaseSchedule phase_schedule) -> void {
    controller_.configure(phase_schedule);
  }

  auto send_halt_request(protocol::HaltPhaseRequest request = {})
      -> protocol::HaltPhaseReply {
    protocol::HaltPhaseReply reply;
    controller_.process(request, reply);
    return reply;
  }

  auto send_resume_request() -> protocol::ResumePhaseReply {
    constexpr protocol::ResumePhaseRequest request;
    protocol::ResumePhaseReply reply;
    controller_.process(request, reply);
    return reply;
  }

  static auto TradingPhaseIs(TradingPhase phase) {
    return Optional(Property(&Phase::phase, Eq(phase)));
  }

  static auto TradingStatusIs(TradingStatus status) {
    return Optional(Property(&Phase::status, Eq(status)));
  }

  auto SetUp() -> void override {
    controller_.bind(
        [this](event::PhaseTransition event) { phase = event.phase; });
  }

 private:
  TradingPhaseController controller_;
  TickEventFactory event_factory_;
};

TEST_F(TradingSystemIesTradingPhaseController, PassesScheduledPhase) {
  schedule({{.begin = 12h, .end = 15h, .phase = TradingPhase::Option::Open}});

  tick(12h);
  ASSERT_THAT(phase, TradingPhaseIs(TradingPhase::Option::Open));
  ASSERT_THAT(phase, TradingStatusIs(TradingStatus::Option::Resume));
}

TEST_F(TradingSystemIesTradingPhaseController,
       AcceptsHaltRequestOnScheduledDefaultPhase) {
  tick(12h);

  const auto reply = send_halt_request();

  ASSERT_THAT(reply.result,
              Optional(Eq(protocol::HaltPhaseReply::Result::Halted)));
}

TEST_F(TradingSystemIesTradingPhaseController,
       AcceptsHaltRequestOnScheduledPhase) {
  schedule({{.begin = 12h, .end = 15h, .phase = TradingPhase::Option::Open}});
  tick(12h);

  const auto reply = send_halt_request();

  ASSERT_THAT(reply.result,
              Optional(Eq(protocol::HaltPhaseReply::Result::Halted)));
}

TEST_F(TradingSystemIesTradingPhaseController,
       RejectsHaltRequestWhenSameHaltIsAlreadyRequested) {
  tick(12h);

  send_halt_request();
  const auto reply = send_halt_request();

  ASSERT_THAT(
      reply.result,
      Optional(Eq(protocol::HaltPhaseReply::Result::AlreadyHaltedByRequest)));
}

TEST_F(TradingSystemIesTradingPhaseController,
       RejectsHaltRequestWhenPhaseIsClosed) {
  schedule({{.begin = 12h, .end = 15h, .phase = TradingPhase::Option::Closed}});
  tick(12h);

  const auto reply = send_halt_request();

  ASSERT_THAT(reply.result,
              Optional(Eq(protocol::HaltPhaseReply::Result::UnableToHalt)));
}

TEST_F(TradingSystemIesTradingPhaseController, HaltsOpenPhaseOnNextTick) {
  schedule({{.begin = 12h, .end = 15h, .phase = TradingPhase::Option::Open}});
  tick(12h);

  send_halt_request();

  tick(12h + 1s);

  ASSERT_THAT(phase, TradingStatusIs(TradingStatus::Option::Halt));
}

TEST_F(TradingSystemIesTradingPhaseController, SetsAllowCancelsOnHalting) {
  schedule({{.begin = 12h, .end = 15h, .phase = TradingPhase::Option::Open}});
  tick(12h);

  send_halt_request(protocol::HaltPhaseRequest{.allow_cancels = true});

  tick(12h + 1s);

  ASSERT_THAT(phase->settings(),
              Optional(Field(&Phase::Settings::allow_cancels, Eq(true))));
}

TEST_F(TradingSystemIesTradingPhaseController,
       RejectsHaltRequestOnHaltedPhase) {
  schedule({{.begin = 12h, .end = 15h, .phase = TradingPhase::Option::Open},
            {.begin = 13h, .end = 14h, .phase = TradingStatus::Option::Halt}});
  tick(13h);

  const auto reply = send_halt_request();

  ASSERT_THAT(reply.result,
              Optional(Eq(protocol::HaltPhaseReply::Result::UnableToHalt)));
}

TEST_F(TradingSystemIesTradingPhaseController,
       DoesNotHaltPhaseAfterScheduledHalt) {
  schedule({{.begin = 12h, .end = 15h, .phase = TradingPhase::Option::Open},
            {.begin = 13h, .end = 14h, .phase = TradingStatus::Option::Halt}});
  tick(12h);

  send_halt_request();
  tick(12h + 1s);
  ASSERT_THAT(phase, TradingStatusIs(TradingStatus::Option::Halt));

  // Scheduled Open Halt phase
  tick(13h);
  // Scheduled Open Resume phase
  tick(14h);

  ASSERT_THAT(phase, TradingStatusIs(TradingStatus::Option::Resume));
}

TEST_F(TradingSystemIesTradingPhaseController,
       DoesNotHaltPhaseAfterScheduledClosed) {
  schedule({{.begin = 12h, .end = 15h, .phase = TradingPhase::Option::Open},
            {.begin = 13h, .end = 14h, .phase = TradingPhase::Option::Closed}});
  tick(12h);

  send_halt_request();
  tick(12h + 1s);
  ASSERT_THAT(phase, TradingStatusIs(TradingStatus::Option::Halt));

  // Scheduled Closed phase
  tick(13h);
  // Scheduled Open Resume phase
  tick(14h);

  ASSERT_THAT(phase, TradingStatusIs(TradingStatus::Option::Resume));
}

TEST_F(TradingSystemIesTradingPhaseController,
       DoesNotResumeWithoutActivePhase) {
  const auto reply = send_resume_request();

  ASSERT_THAT(reply.result,
              Eq(protocol::ResumePhaseReply::Result::NoRequestedHalt));
}

TEST_F(TradingSystemIesTradingPhaseController,
       DoesNotResumeWithoutRequstedHalt) {
  schedule({{.begin = 12h, .end = 13h, .phase = TradingPhase::Option::Open}});
  tick(12h);

  const auto reply = send_resume_request();
  ASSERT_THAT(reply.result,
              Eq(protocol::ResumePhaseReply::Result::NoRequestedHalt));
}

TEST_F(TradingSystemIesTradingPhaseController, DoesNotResumeScheduledHalt) {
  schedule({{.begin = 12h, .end = 13h, .phase = TradingPhase::Option::Open},
            {.begin = 13h, .end = 14h, .phase = TradingStatus::Option::Halt}});
  tick(13h);

  const auto reply = send_resume_request();
  ASSERT_THAT(reply.result,
              Eq(protocol::ResumePhaseReply::Result::NoRequestedHalt));
}

TEST_F(TradingSystemIesTradingPhaseController, ResumesRequestedHalt) {
  schedule({{.begin = 12h, .end = 13h, .phase = TradingPhase::Option::Open}});
  tick(12h);

  send_halt_request();
  tick(12h + 1s);

  const auto reply = send_resume_request();
  tick(12h + 2s);
  ASSERT_THAT(reply.result, Eq(protocol::ResumePhaseReply::Result::Resumed));
  ASSERT_THAT(phase, TradingStatusIs(TradingStatus::Option::Resume));
}

TEST_F(TradingSystemIesTradingPhaseController,
       PassesScheduledTradeAtLastPhase) {
  schedule(
      {{.begin = 12h, .end = 15h, .phase = TradingPhase::Option::PostTrading}});

  tick(12h);

  ASSERT_THAT(phase, TradingPhaseIs(TradingPhase::Option::PostTrading));
  ASSERT_THAT(phase, TradingStatusIs(TradingStatus::Option::Resume));
}

TEST_F(TradingSystemIesTradingPhaseController,
       EntersTradeAtLastPhaseFromClosedPhase) {
  schedule({{.begin = 11h, .end = 12h, .phase = TradingPhase::Option::Closed},
            {.begin = 12h,
             .end = 15h,
             .phase = TradingPhase::Option::PostTrading}});
  tick(11h);

  tick(12h);

  ASSERT_THAT(phase, TradingPhaseIs(TradingPhase::Option::PostTrading));
}

TEST_F(TradingSystemIesTradingPhaseController,
       LeavesTradeAtLastPhaseAtItsEndTimeIgnoringEndTimeRange) {
  schedule({{.begin = 12h,
             .end = 15h,
             .end_range = 5min,
             .phase = TradingPhase::Option::PostTrading},
            {.begin = 15h, .end = 16h, .phase = TradingPhase::Option::Closed}});
  tick(12h);

  tick(15h);

  ASSERT_THAT(phase, TradingPhaseIs(TradingPhase::Option::Closed));
}

TEST_F(TradingSystemIesTradingPhaseController,
       HaltsTradeAtLastPhaseEnteredFromOpenPhase) {
  schedule({{.begin = 11h, .end = 12h, .phase = TradingPhase::Option::Open},
            {.begin = 12h,
             .end = 15h,
             .phase = TradingPhase::Option::PostTrading}});
  tick(11h);
  tick(12h);

  const auto reply = send_halt_request();

  ASSERT_THAT(reply.result,
              Optional(Eq(protocol::HaltPhaseReply::Result::Halted)));
  ASSERT_THAT(phase, TradingPhaseIs(TradingPhase::Option::PostTrading));
  ASSERT_THAT(phase, TradingStatusIs(TradingStatus::Option::Halt));
}

TEST_F(TradingSystemIesTradingPhaseController,
       ResumesRequestedHaltOnTradeAtLastPhase) {
  schedule(
      {{.begin = 12h, .end = 15h, .phase = TradingPhase::Option::PostTrading}});
  tick(12h);
  send_halt_request();

  const auto reply = send_resume_request();

  ASSERT_THAT(reply.result, Eq(protocol::ResumePhaseReply::Result::Resumed));
  ASSERT_THAT(phase, TradingPhaseIs(TradingPhase::Option::PostTrading));
  ASSERT_THAT(phase, TradingStatusIs(TradingStatus::Option::Resume));
}

struct TradingSystemIesAuctionController : public Test {
  std::vector<Phase> reported_phases;
  std::chrono::seconds captured_low{0};
  std::chrono::seconds captured_high{0};

  auto SetUp() -> void override {
    event_factory_.set_tz_clock(utc_);
    controller_.set_tz_clock(utc_);
    controller_.set_system_clock([this] { return current_time_; });
    controller_.bind([this](event::PhaseTransition event) {
      reported_phases.push_back(event.phase);
    });
    controller_.set_uncross_delay_generator(
        [this](std::chrono::seconds low,
               std::chrono::seconds high) -> std::chrono::seconds {
          captured_low = low;
          captured_high = high;
          return uncross_offset_;
        });
  }

  auto schedule(const PhaseSchedule& phase_schedule) -> void {
    controller_.configure(phase_schedule);
  }

  auto set_uncross_offset(const std::chrono::seconds offset) -> void {
    uncross_offset_ = offset;
  }

  auto set_venue_time_zone(const core::TzClock& tz_clock) -> void {
    event_factory_.set_tz_clock(tz_clock);
    controller_.set_tz_clock(tz_clock);
  }

  auto tick(std::chrono::microseconds time_of_day) -> void {
    current_time_ = core::sys_us{time_of_day};
    controller_.update(event_factory_.create_tick_event(current_time_));
  }

  auto send_halt_request() -> protocol::HaltPhaseReply {
    protocol::HaltPhaseReply reply;
    controller_.process(protocol::HaltPhaseRequest{}, reply);
    return reply;
  }

  auto send_resume_request() -> protocol::ResumePhaseReply {
    protocol::ResumePhaseReply reply;
    controller_.process(protocol::ResumePhaseRequest{}, reply);
    return reply;
  }

  auto send_resume_with_auction_request(
      std::chrono::seconds end_time, std::chrono::minutes end_time_range = 0min)
      -> protocol::ResumePhaseReply {
    protocol::ResumePhaseReply reply;
    controller_.process(
        protocol::ResumePhaseRequest{
            .auction =
                protocol::ResumePhaseRequest::Auction{
                    .end_time = end_time, .end_time_range = end_time_range}},
        reply);
    return reply;
  }

  static auto call_of(TradingPhase auction_phase) -> Phase {
    return {auction_phase, TradingStatus::Option::Resume, {}};
  }

  static auto uncrossing_of(TradingPhase auction_phase) -> Phase {
    return {auction_phase, TradingStatus::Option::Halt, {}};
  }

  static auto open_phase() -> Phase {
    return {TradingPhase::Option::Open, TradingStatus::Option::Resume, {}};
  }

  static auto halted_open_phase() -> Phase {
    return {TradingPhase::Option::Open,
            TradingStatus::Option::Halt,
            {.allow_cancels = false}};
  }

  static auto closed_phase() -> Phase {
    return {TradingPhase::Option::Closed, TradingStatus::Option::Halt, {}};
  }

  static auto trade_at_last_phase() -> Phase {
    return {
        TradingPhase::Option::PostTrading, TradingStatus::Option::Resume, {}};
  }

 private:
  core::sys_us current_time_;
  std::chrono::seconds uncross_offset_{0};
  core::TzClock utc_{"UTC"};
  TickEventFactory event_factory_;
  TradingPhaseController controller_;
};

TEST_F(TradingSystemIesAuctionController,
       ReportsCallSubPhaseWhenAuctionStarts) {
  schedule({{.begin = 9h,
             .end = 10h,
             .phase = TradingPhase::Option::OpeningAuction}});

  tick(9h);

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::OpeningAuction)));
}

TEST_F(TradingSystemIesAuctionController,
       UncrossesAtConfiguredEndAndJumpsToScheduledPhase) {
  set_uncross_offset(0s);
  schedule({{.begin = 16h,
             .end = 17h,
             .phase = TradingPhase::Option::ClosingAuction},
            {.begin = 17h, .end = 18h, .phase = TradingPhase::Option::Closed}});

  tick(16h);
  tick(17h);

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::ClosingAuction),
                          uncrossing_of(TradingPhase::Option::ClosingAuction),
                          closed_phase()));
}

TEST_F(TradingSystemIesAuctionController,
       HoldsCallSubPhaseUntilSubMinuteConfiguredEnd) {
  set_uncross_offset(0s);
  schedule({{.begin = 16h,
             .end = 16h + 30s,
             .phase = TradingPhase::Option::ClosingAuction},
            {.begin = 16h + 30s,
             .end = 17h,
             .phase = TradingPhase::Option::Closed}});

  tick(16h);
  tick(16h + 29s);

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::ClosingAuction)));
}

TEST_F(TradingSystemIesAuctionController, UncrossesAtSubMinuteConfiguredEnd) {
  set_uncross_offset(0s);
  schedule({{.begin = 16h,
             .end = 16h + 30s,
             .phase = TradingPhase::Option::ClosingAuction},
            {.begin = 16h + 30s,
             .end = 17h,
             .phase = TradingPhase::Option::Closed}});

  tick(16h);
  tick(16h + 30s);

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::ClosingAuction),
                          uncrossing_of(TradingPhase::Option::ClosingAuction),
                          closed_phase()));
}

TEST_F(TradingSystemIesAuctionController,
       FallsBackToOpenWhenNoPhaseIsScheduledAtAuctionEnd) {
  set_uncross_offset(0s);
  schedule({{.begin = 9h,
             .end = 10h,
             .phase = TradingPhase::Option::OpeningAuction}});

  tick(9h);
  tick(10h);

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::OpeningAuction),
                          uncrossing_of(TradingPhase::Option::OpeningAuction),
                          open_phase()));
}

TEST_F(TradingSystemIesAuctionController, ChainsConsecutiveAuctions) {
  set_uncross_offset(0s);
  schedule(
      {{.begin = 9h, .end = 10h, .phase = TradingPhase::Option::OpeningAuction},
       {.begin = 10h,
        .end = 11h,
        .phase = TradingPhase::Option::IntradayAuction}});

  tick(9h);
  tick(10h);
  tick(11h);

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::OpeningAuction),
                          uncrossing_of(TradingPhase::Option::OpeningAuction),
                          call_of(TradingPhase::Option::IntradayAuction),
                          uncrossing_of(TradingPhase::Option::IntradayAuction),
                          open_phase()));
}

TEST_F(TradingSystemIesAuctionController,
       RandomisesUncrossingWithinRangeAndHoldsPastConfiguredEnd) {
  set_uncross_offset(2min);
  schedule({{.begin = 9h,
             .end = 10h,
             .end_range = 5min,
             .phase = TradingPhase::Option::OpeningAuction}});

  tick(9h);
  tick(10h);  // configured end reached, but the randomised uncross is later

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::OpeningAuction)));
  EXPECT_EQ(captured_low, -5min);
  EXPECT_EQ(captured_high, 5min);

  tick(10h + 2min);

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::OpeningAuction),
                          uncrossing_of(TradingPhase::Option::OpeningAuction),
                          open_phase()));
}

TEST_F(TradingSystemIesAuctionController,
       FallsBackToOpenWhenScheduledPhaseEndedBeforeUncrossingCompleted) {
  set_uncross_offset(40min);
  schedule(
      {{.begin = 9h, .end = 10h, .phase = TradingPhase::Option::OpeningAuction},
       {.begin = 10h,
        .end = 10h + 30min,
        .phase = TradingPhase::Option::Closed}});

  tick(9h);
  tick(10h + 15min);  // held: auction owns the timeline, scheduler is ignored

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::OpeningAuction)));

  tick(10h + 40min);  // completes after the scheduled Closed window has elapsed

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::OpeningAuction),
                          uncrossing_of(TradingPhase::Option::OpeningAuction),
                          open_phase()));
}

TEST_F(TradingSystemIesAuctionController,
       JumpsToScheduledPhaseStillActiveWhenUncrossingOverruns) {
  set_uncross_offset(40min);
  schedule(
      {{.begin = 9h, .end = 10h, .phase = TradingPhase::Option::OpeningAuction},
       {.begin = 10h, .end = 11h, .phase = TradingPhase::Option::Closed}});

  tick(9h);
  tick(10h + 40min);  // overruns, but the scheduled Closed window is still open

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::OpeningAuction),
                          uncrossing_of(TradingPhase::Option::OpeningAuction),
                          closed_phase()));
}

TEST_F(TradingSystemIesAuctionController,
       JumpsToScheduledAtEndTimePhaseForEarlyUncrossing) {
  set_uncross_offset(-5min);
  schedule(
      {{.begin = 9h, .end = 10h, .phase = TradingPhase::Option::OpeningAuction},
       {.begin = 10h, .end = 11h, .phase = TradingPhase::Option::Closed}});

  tick(9h);
  tick(9h + 55min);
  tick(9h + 56min);  // still inside the auction's scheduled window

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::OpeningAuction),
                          uncrossing_of(TradingPhase::Option::OpeningAuction),
                          closed_phase()));
}

TEST_F(TradingSystemIesAuctionController,
       JumpsToTradeAtLastScheduledAfterClosingAuction) {
  set_uncross_offset(0s);
  schedule(
      {{.begin = 16h,
        .end = 17h,
        .phase = TradingPhase::Option::ClosingAuction},
       {.begin = 17h, .end = 18h, .phase = TradingPhase::Option::PostTrading},
       {.begin = 18h, .end = 19h, .phase = TradingPhase::Option::Closed}});

  tick(16h);
  tick(17h);
  tick(18h);

  ASSERT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::ClosingAuction),
                          uncrossing_of(TradingPhase::Option::ClosingAuction),
                          trade_at_last_phase(),
                          closed_phase()));
}

TEST_F(TradingSystemIesAuctionController, RejectsHaltRequestDuringAuction) {
  schedule({{.begin = 9h,
             .end = 10h,
             .phase = TradingPhase::Option::OpeningAuction}});
  tick(9h);

  const auto reply = send_halt_request();

  EXPECT_THAT(
      reply.result,
      Optional(Eq(protocol::HaltPhaseReply::Result::AuctionInProgress)));
  EXPECT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::OpeningAuction)));
}

TEST_F(TradingSystemIesAuctionController, RejectsResumeRequestDuringAuction) {
  schedule({{.begin = 9h,
             .end = 10h,
             .phase = TradingPhase::Option::OpeningAuction}});
  tick(9h);

  const auto reply = send_resume_request();

  EXPECT_THAT(reply.result,
              Eq(protocol::ResumePhaseReply::Result::AuctionInProgress));
  EXPECT_THAT(reported_phases,
              ElementsAre(call_of(TradingPhase::Option::OpeningAuction)));
}

TEST_F(TradingSystemIesAuctionController,
       StartsAuctionEvenWhenPhaseWasHaltedByRequest) {
  schedule({{.begin = 8h, .end = 9h, .phase = TradingPhase::Option::Open},
            {.begin = 9h,
             .end = 10h,
             .phase = TradingPhase::Option::OpeningAuction}});

  tick(8h);
  send_halt_request();
  tick(9h);

  ASSERT_THAT(reported_phases,
              ElementsAre(open_phase(),
                          Phase(TradingPhase::Option::Open,
                                TradingStatus::Option::Halt,
                                {.allow_cancels = false}),
                          call_of(TradingPhase::Option::OpeningAuction)));
}

struct TradingSystemIesUnscheduledAuctionController
    : public TradingSystemIesAuctionController {
  auto halt_by_request_at(std::chrono::microseconds time_of_day) -> void {
    tick(time_of_day);
    send_halt_request();
  }

  static auto unscheduled_call() -> Phase {
    return call_of(TradingPhase::Option::UnscheduledIntradayAuction);
  }

  static auto unscheduled_uncrossing() -> Phase {
    return uncrossing_of(TradingPhase::Option::UnscheduledIntradayAuction);
  }
};

TEST_F(TradingSystemIesUnscheduledAuctionController,
       KeepsRequestedHaltWhenAuctionEndTimeHasPassed) {
  halt_by_request_at(10h);

  const auto reply = send_resume_with_auction_request(9h);

  EXPECT_THAT(
      reply.result,
      Eq(protocol::ResumePhaseReply::Result::AuctionEndTimeNotInFuture));
  EXPECT_THAT(reported_phases, ElementsAre(open_phase(), halted_open_phase()));
}

TEST_F(TradingSystemIesUnscheduledAuctionController,
       RejectsAuctionEndTimePassedInVenueTimeZone) {
  set_venue_time_zone(core::TzClock{"Africa/Johannesburg"});  // UTC+2
  halt_by_request_at(7h + 30min);

  const auto reply = send_resume_with_auction_request(9h);

  EXPECT_THAT(
      reply.result,
      Eq(protocol::ResumePhaseReply::Result::AuctionEndTimeNotInFuture));
}

TEST_F(TradingSystemIesUnscheduledAuctionController,
       ResumesWithoutAuctionAfterRejectedAuctionEndTime) {
  halt_by_request_at(10h);
  send_resume_with_auction_request(9h);

  const auto reply = send_resume_request();

  EXPECT_THAT(reply.result, Eq(protocol::ResumePhaseReply::Result::Resumed));
  EXPECT_THAT(reported_phases,
              ElementsAre(open_phase(), halted_open_phase(), open_phase()));
}

TEST_F(TradingSystemIesUnscheduledAuctionController,
       ResumesRequestedHaltStraightIntoUnscheduledAuctionCall) {
  halt_by_request_at(9h);

  const auto reply = send_resume_with_auction_request(10h);

  EXPECT_THAT(reply.result, Eq(protocol::ResumePhaseReply::Result::Resumed));
  EXPECT_THAT(
      reported_phases,
      ElementsAre(open_phase(), halted_open_phase(), unscheduled_call()));
}

TEST_F(TradingSystemIesUnscheduledAuctionController,
       DrawsUncrossingWithinEndTimeRangeNotBeforeResumeTime) {
  halt_by_request_at(9h + 30min);

  send_resume_with_auction_request(9h + 40min, 15min);

  EXPECT_EQ(captured_low, -10min);
  EXPECT_EQ(captured_high, 15min);
}

TEST_F(TradingSystemIesUnscheduledAuctionController,
       UncrossesAtDrawnTimeAndFallsBackToOpenWhenNothingIsScheduled) {
  set_uncross_offset(2min);
  halt_by_request_at(9h);
  send_resume_with_auction_request(10h, 5min);

  tick(10h + 1min);
  ASSERT_THAT(
      reported_phases,
      ElementsAre(open_phase(), halted_open_phase(), unscheduled_call()));

  tick(10h + 2min);

  EXPECT_THAT(reported_phases,
              ElementsAre(open_phase(),
                          halted_open_phase(),
                          unscheduled_call(),
                          unscheduled_uncrossing(),
                          open_phase()));
}

TEST_F(TradingSystemIesUnscheduledAuctionController,
       EntersPhaseScheduledAtAuctionEndAfterEarlyUncrossing) {
  set_uncross_offset(-5min);
  schedule({{.begin = 11h, .end = 12h, .phase = TradingPhase::Option::Closed}});
  halt_by_request_at(9h);
  send_resume_with_auction_request(11h, 5min);

  tick(10h + 55min);

  EXPECT_THAT(reported_phases,
              ElementsAre(open_phase(),
                          halted_open_phase(),
                          unscheduled_call(),
                          unscheduled_uncrossing(),
                          closed_phase()));
}

TEST_F(TradingSystemIesUnscheduledAuctionController,
       FollowsScheduleAfterEnteringScheduledPhaseAtAuctionEnd) {
  schedule({{.begin = 11h, .end = 12h, .phase = TradingPhase::Option::Closed}});
  halt_by_request_at(9h);
  send_resume_with_auction_request(11h);

  tick(11h);
  tick(11h + 1s);
  tick(12h);

  EXPECT_THAT(reported_phases,
              ElementsAre(open_phase(),
                          halted_open_phase(),
                          unscheduled_call(),
                          unscheduled_uncrossing(),
                          closed_phase(),
                          open_phase()));
}

}  // namespace
}  // namespace simulator::trading_system::ies::test