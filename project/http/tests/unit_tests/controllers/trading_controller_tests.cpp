#include <gmock/gmock.h>

#include <chrono>
#include <tuple>

#include "core/common/return_code.hpp"
#include "ih/controllers/trading_controller.hpp"
#include "ih/utils/response_formatters.hpp"
#include "mocks/trading_admin_request_receiver.hpp"

namespace simulator::http::test {
namespace {

using namespace testing;  // NOLINT

struct HttpTradingControllerTest : Test {
  auto bind_channel() -> void {
    std::shared_ptr<middleware::TradingAdminRequestReceiver> receiver_pointer{
        std::addressof(receiver_), [](auto* /*pointer*/) {}};
    middleware::bind_trading_admin_channel(receiver_pointer);
  }

  TradingControllerImpl controller;

 protected:
  NiceMock<mock::TradingAdminRequestReceiver> receiver_;

  auto TearDown() -> void override {
    middleware::release_trading_admin_channel();
  }
};

struct HttpTradingControllerHaltTest : HttpTradingControllerTest {
  auto set_halt_request_reply(protocol::HaltPhaseReply::Result result) -> void {
    ON_CALL(receiver_,
            process(A<const protocol::HaltPhaseRequest&>(),
                    A<protocol::HaltPhaseReply&>()))
        .WillByDefault(
            Invoke([result]([[maybe_unused]] const auto& request, auto& reply) {
              reply.result = result;
            }));
  }
};

TEST_F(HttpTradingControllerHaltTest,
       RepliesInternalServerErrorOnHaltRequestWithoutJsonBody) {
  const auto [code, body] = TradingControllerImpl{}.halt("body");

  ASSERT_EQ(code, Pistache::Http::Code::Internal_Server_Error);
  ASSERT_EQ(
      body,
      format_result_response("Failed to unmarshall request body: failed to "
                             "parse Halt JSON object."));
}

TEST_F(HttpTradingControllerHaltTest,
       RepliesInternalServerErrorOnHaltRequestWithoutAllowCancelsField) {
  const auto [code, body] = TradingControllerImpl{}.halt("{}");

  ASSERT_EQ(code, Pistache::Http::Code::Internal_Server_Error);
  ASSERT_EQ(
      body,
      format_result_response(
          R"(Failed to unmarshall request body: missing required field "allowCancels".)"));
}

TEST_F(HttpTradingControllerHaltTest,
       RepliesInternalServerErrorOnHaltIfReceiverIsNotBound) {
  const auto [code, body] = controller.halt(R"({"allowCancels": true})");

  ASSERT_EQ(code, Pistache::Http::Code::Internal_Server_Error);
  ASSERT_EQ(body, format_result_response("Failed to process the request."));
}

TEST_F(HttpTradingControllerHaltTest, RepliesOkIfHaltRequestIsApplied) {
  bind_channel();
  set_halt_request_reply(protocol::HaltPhaseReply::Result::Halted);

  const auto [code, body] = controller.halt(R"({"allowCancels": true})");

  ASSERT_EQ(code, Pistache::Http::Code::Ok);
  ASSERT_EQ(body,
            format_result_response("The market was successfully halted."));
}

TEST_F(HttpTradingControllerHaltTest, RepliesConflictIfMarketIsAlreadyHalted) {
  bind_channel();
  set_halt_request_reply(
      protocol::HaltPhaseReply::Result::AlreadyHaltedByRequest);

  const auto [code, body] = controller.halt(R"({"allowCancels": true})");

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(body, format_result_response("The market is already halted."));
}

TEST_F(HttpTradingControllerHaltTest, RepliesNotFoundIfNoActivePhase) {
  bind_channel();
  set_halt_request_reply(protocol::HaltPhaseReply::Result::NoActivePhase);

  const auto [code, body] = controller.halt(R"({"allowCancels": true})");

  ASSERT_EQ(code, Pistache::Http::Code::Not_Found);
  ASSERT_EQ(body, format_result_response("There is no phase to halt."));
}

TEST_F(HttpTradingControllerHaltTest, RepliesConflictIfUnableToHalt) {
  bind_channel();
  set_halt_request_reply(protocol::HaltPhaseReply::Result::UnableToHalt);

  const auto [code, body] = controller.halt(R"({"allowCancels": true})");

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(body, format_result_response("Unable to halt the phase."));
}

TEST_F(HttpTradingControllerHaltTest, RepliesConflictIfAuctionIsInProgress) {
  bind_channel();
  set_halt_request_reply(protocol::HaltPhaseReply::Result::AuctionInProgress);

  const auto [code, body] = controller.halt(R"({"allowCancels": true})");

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(body,
            format_result_response(
                "Cannot halt the market while an auction is in progress."));
}

struct HttpTradingControllerResumeTest : HttpTradingControllerTest {
  auto set_resume_request_reply(protocol::ResumePhaseReply::Result result)
      -> void {
    ON_CALL(receiver_,
            process(A<const protocol::ResumePhaseRequest&>(),
                    A<protocol::ResumePhaseReply&>()))
        .WillByDefault(
            Invoke([result]([[maybe_unused]] const auto& request, auto& reply) {
              reply.result = result;
            }));
  }
};

TEST_F(HttpTradingControllerResumeTest, RepliesBadRequestOnMalformedBody) {
  const auto [code, body] = controller.resume(R"({"auction": "yes"})");

  ASSERT_EQ(code, Pistache::Http::Code::Bad_Request);
  ASSERT_EQ(
      body,
      format_result_response(
          R"(Failed to unmarshall request body: "auction" must be a boolean.)"));
}

TEST_F(HttpTradingControllerResumeTest, DoesNotSendRequestOnMalformedBody) {
  bind_channel();

  EXPECT_CALL(receiver_,
              process(A<const protocol::ResumePhaseRequest&>(),
                      A<protocol::ResumePhaseReply&>()))
      .Times(0);

  std::ignore = controller.resume(R"({"auction": "yes"})");
}

TEST_F(HttpTradingControllerResumeTest, SendsPlainResumeRequestOnEmptyBody) {
  bind_channel();

  EXPECT_CALL(receiver_,
              process(TypedEq<const protocol::ResumePhaseRequest&>(
                          protocol::ResumePhaseRequest{}),
                      A<protocol::ResumePhaseReply&>()));

  std::ignore = controller.resume("");
}

// NOLINTBEGIN(*magic-numbers*)
TEST_F(HttpTradingControllerResumeTest, SendsResumeRequestWithAuctionFromBody) {
  bind_channel();
  protocol::ResumePhaseRequest expected_request;
  expected_request.auction = protocol::ResumePhaseRequest::Auction{
      .end_time = std::chrono::hours{13} + std::chrono::minutes{45},
      .end_time_range = std::chrono::minutes{5}};

  EXPECT_CALL(
      receiver_,
      process(TypedEq<const protocol::ResumePhaseRequest&>(expected_request),
              A<protocol::ResumePhaseReply&>()));

  std::ignore = controller.resume(
      R"({"auction": true, "auctionEndTime": "13:45", "auctionEndTimeRange": 5})");
}
// NOLINTEND(*magic-numbers*)

TEST_F(HttpTradingControllerResumeTest,
       RepliesInternalServerErrorOnResumeRequestIfReceiverIsNotBound) {
  const auto [code, body] = controller.resume("");

  ASSERT_EQ(code, Pistache::Http::Code::Internal_Server_Error);
  ASSERT_EQ(body, format_result_response("Failed to process the request."));
}

TEST_F(HttpTradingControllerResumeTest, RepliesOkIfResumeRequestIsApplied) {
  bind_channel();
  set_resume_request_reply(protocol::ResumePhaseReply::Result::Resumed);

  const auto [code, body] = controller.resume("");

  ASSERT_EQ(code, Pistache::Http::Code::Ok);
  ASSERT_EQ(body,
            format_result_response("The market was successfully resumed."));
}

TEST_F(HttpTradingControllerResumeTest, RepliesConflictIfNoRequestedHalt) {
  bind_channel();
  set_resume_request_reply(protocol::ResumePhaseReply::Result::NoRequestedHalt);

  const auto [code, body] = controller.resume("");

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(body,
            format_result_response("There is no halt request to terminate."));
}

TEST_F(HttpTradingControllerResumeTest, RepliesConflictIfAuctionIsInProgress) {
  bind_channel();
  set_resume_request_reply(
      protocol::ResumePhaseReply::Result::AuctionInProgress);

  const auto [code, body] = controller.resume("");

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(body,
            format_result_response(
                "Cannot resume the market while an auction is in progress."));
}

TEST_F(HttpTradingControllerResumeTest,
       RepliesConflictIfAuctionIsNotAllowedFromTradeAtLast) {
  bind_channel();
  set_resume_request_reply(
      protocol::ResumePhaseReply::Result::AuctionNotAllowedFromTradeAtLast);

  const auto [code, body] = controller.resume("");

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(body,
            format_result_response(
                "Cannot resume with an auction from the TradeAtLast phase."));
}

TEST_F(HttpTradingControllerResumeTest,
       RepliesBadRequestIfAuctionEndTimeIsNotInFuture) {
  bind_channel();
  set_resume_request_reply(
      protocol::ResumePhaseReply::Result::AuctionEndTimeNotInFuture);

  const auto [code, body] = controller.resume("");

  ASSERT_EQ(code, Pistache::Http::Code::Bad_Request);
  ASSERT_EQ(body,
            format_result_response("The auction end time must be later than "
                                   "the current venue time."));
}

struct HttpTradingControllerStoreMarketStateTest : HttpTradingControllerTest {
  auto set_store_request_reply(core::code::StoreMarketState result) -> void {
    ON_CALL(receiver_,
            process(A<const protocol::StoreMarketStateRequest&>(),
                    A<protocol::StoreMarketStateReply&>()))
        .WillByDefault(
            Invoke([result]([[maybe_unused]] const auto& request, auto& reply) {
              reply.result = result;
            }));
  }
};

TEST_F(
    HttpTradingControllerStoreMarketStateTest,
    RepliesInternalServerErrorOnStoreMarketStateRequestIfReceiverIsNotBound) {
  const auto [code, body] = controller.store_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Internal_Server_Error);
  ASSERT_EQ(body, format_result_response("Failed to process the request."));
}

TEST_F(HttpTradingControllerStoreMarketStateTest,
       RepliesCreatedIfMarketStateWasStored) {
  bind_channel();
  set_store_request_reply(core::code::StoreMarketState::Stored);

  const auto [code, body] = controller.store_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Created);
  ASSERT_EQ(body,
            format_result_response(
                "Matching engine state has been successfully persisted."));
}

TEST_F(HttpTradingControllerStoreMarketStateTest,
       RepliesForbiddenIfPersistenceDisabled) {
  bind_channel();
  set_store_request_reply(core::code::StoreMarketState::PersistenceDisabled);

  const auto [code, body] = controller.store_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Forbidden);
  ASSERT_EQ(body, format_result_response("Persistence is disabled."));
}

TEST_F(HttpTradingControllerStoreMarketStateTest,
       RepliesConflictIfPersistenceFilePathIsEmpty) {
  bind_channel();
  set_store_request_reply(
      core::code::StoreMarketState::PersistenceFilePathIsEmpty);

  const auto [code, body] = controller.store_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(body,
            format_result_response("The persistence file path is empty."));
}

TEST_F(HttpTradingControllerStoreMarketStateTest,
       RepliesConflictIfPersistenceFilePathUnreachable) {
  bind_channel();
  set_store_request_reply(
      core::code::StoreMarketState::PersistenceFilePathIsUnreachable);

  const auto [code, body] = controller.store_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(
      body,
      format_result_response("The persistence file path is unreachable."));
}

TEST_F(HttpTradingControllerStoreMarketStateTest,
       RepliesConflictIfErrorWhenOpeningPersistenceFile) {
  bind_channel();
  set_store_request_reply(
      core::code::StoreMarketState::ErrorWhenOpeningPersistenceFile);

  const auto [code, body] = controller.store_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(body,
            format_result_response(
                "An error occurs when opening the persistence file."));
}

TEST_F(HttpTradingControllerStoreMarketStateTest,
       RepliesConflictIfErrorWhenWritingToPersistenceFile) {
  bind_channel();
  set_store_request_reply(
      core::code::StoreMarketState::ErrorWhenWritingToPersistenceFile);

  const auto [code, body] = controller.store_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(body,
            format_result_response(
                "An error occurs when writing to the persistence file."));
}

struct HttpTradingControllerRecoverMarketStateTest : HttpTradingControllerTest {
  auto set_recover_request_reply(
      protocol::RecoverMarketStateReply recover_reply) -> void {
    ON_CALL(receiver_,
            process(A<const protocol::RecoverMarketStateRequest&>(),
                    A<protocol::RecoverMarketStateReply&>()))
        .WillByDefault(Invoke(
            [recover_reply = std::move(recover_reply)](
                [[maybe_unused]] const auto& request, auto& reply) mutable {
              reply = std::move(recover_reply);
            }));
  }
};

TEST_F(
    HttpTradingControllerRecoverMarketStateTest,
    RepliesInternalServerErrorOnRecoverMarketStateRequestIfReceiverIsNotBound) {
  const auto [code, body] = controller.recover_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Internal_Server_Error);
  ASSERT_EQ(body, format_result_response("Failed to process the request."));
}

TEST_F(HttpTradingControllerRecoverMarketStateTest,
       RepliesCreatedIfMarketStateWasRecovered) {
  bind_channel();
  set_recover_request_reply({core::code::RecoverMarketState::Recovered, {}});

  const auto [code, body] = controller.recover_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Created);
  ASSERT_EQ(body,
            format_result_response(
                "Matching engine state has been successfully recovered."));
}

TEST_F(HttpTradingControllerRecoverMarketStateTest,
       RepliesForbiddenIfPersistenceDisabled) {
  bind_channel();
  set_recover_request_reply(
      {core::code::RecoverMarketState::PersistenceDisabled, {}});

  const auto [code, body] = controller.recover_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Forbidden);
  ASSERT_EQ(body, format_result_response("Persistence is disabled."));
}

TEST_F(HttpTradingControllerRecoverMarketStateTest,
       RepliesConflictIfPersistenceFilePathIsEmpty) {
  bind_channel();
  set_recover_request_reply(
      {core::code::RecoverMarketState::PersistenceFilePathIsEmpty, {}});

  const auto [code, body] = controller.recover_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(body,
            format_result_response("The persistence file path is empty."));
}

TEST_F(HttpTradingControllerRecoverMarketStateTest,
       RepliesConflictIfPersistenceFilePathUnreachable) {
  bind_channel();
  set_recover_request_reply(
      {core::code::RecoverMarketState::PersistenceFilePathIsUnreachable, {}});

  const auto [code, body] = controller.recover_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(
      body,
      format_result_response("The persistence file path is unreachable."));
}

TEST_F(HttpTradingControllerRecoverMarketStateTest,
       RepliesConflictIfErrorWhenOpeningPersistenceFile) {
  bind_channel();
  set_recover_request_reply(
      {core::code::RecoverMarketState::ErrorWhenOpeningPersistenceFile, {}});

  const auto [code, body] = controller.recover_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Conflict);
  ASSERT_EQ(body,
            format_result_response(
                "An error occurs when opening the persistence file."));
}

TEST_F(HttpTradingControllerRecoverMarketStateTest,
       RepliesInternalServerErrorIfPersistenceFileIsMalformed) {
  bind_channel();
  set_recover_request_reply(
      {core::code::RecoverMarketState::PersistenceFileIsMalformed, {}});

  const auto [code, body] = controller.recover_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Internal_Server_Error);
  ASSERT_EQ(body, format_result_response("The persistence file is malformed."));
}

TEST_F(HttpTradingControllerRecoverMarketStateTest,
       RepliesErrorMessageIfPersistenceFileIsMalformed) {
  bind_channel();
  set_recover_request_reply(
      {core::code::RecoverMarketState::PersistenceFileIsMalformed,
       {"Error message"}});

  const auto [code, body] = controller.recover_market_state();

  ASSERT_EQ(code, Pistache::Http::Code::Internal_Server_Error);
  ASSERT_EQ(body,
            format_result_response(
                "The persistence file is malformed: Error message."));
}

}  // namespace
}  // namespace simulator::http::test
