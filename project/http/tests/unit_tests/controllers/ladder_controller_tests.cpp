#include <fmt/format.h>
#include <gmock/gmock.h>
#include <pistache/http_defs.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "core/domain/attributes.hpp"
#include "core/domain/instrument_descriptor.hpp"
#include "core/domain/party.hpp"
#include "ih/controllers/ladder_controller.hpp"
#include "ih/utils/response_formatters.hpp"
#include "middleware/channels/trading_admin_channel.hpp"
#include "mocks/trading_admin_request_receiver.hpp"
#include "protocol/admin/ladder.hpp"

namespace simulator::http::test {
namespace {

using namespace ::testing;  // NOLINT

// NOLINTBEGIN(*magic-numbers*)

struct HttpLadderController : public Test {
  using Code = Pistache::Http::Code;
  using ReplyResult = protocol::LadderPublicationReply::Result;

  static constexpr std::string_view CurrentVenue{"current_venue"};
  static constexpr std::string_view OtherVenue{"other_venue"};

  // clang-format off
  static constexpr std::string_view FullBody{R"({
    "symbol": "EUR/USD",
    "venueId": "current_venue",
    "securityType": "FXSPOT",
    "securityId": "EU0009652759",
    "securityIdSource": "ISIN",
    "priceCurrency": "EUR",
    "securityExchange": "XOFF",
    "partyRole": "ExecutingFirm",
    "partyId": "LP1",
    "bids": [{"quantity": 1000000, "price": 1.1}],
    "asks": [{"quantity": 2000000, "price": 1.2}]
  })"};
  // clang-format on

  [[nodiscard]]
  static auto body_with(std::string_view members) -> std::string {
    return fmt::format(
        R"({{"venueId":"{}","symbol":"EUR/USD",{}}})", CurrentVenue, members);
  }

  [[nodiscard]]
  static auto body_without_venue() -> std::string {
    return R"({"symbol":"EUR/USD","bids":[{"quantity":100,"price":1.1}]})";
  }

  [[nodiscard]]
  static auto published_reply() -> protocol::LadderPublicationReply {
    protocol::LadderPublicationReply reply;
    reply.result = ReplyResult::Published;
    reply.ladder_id = LadderId{"QT-1"};
    return reply;
  }

  [[nodiscard]]
  static auto refused_reply(ReplyResult result, std::string reason)
      -> protocol::LadderPublicationReply {
    protocol::LadderPublicationReply reply;
    reply.result = result;
    reply.error_message = std::move(reason);
    return reply;
  }

  auto reply_with(const protocol::LadderPublicationReply& reply) -> void {
    ON_CALL(receiver,
            process(A<const protocol::LadderPublicationRequest&>(),
                    A<protocol::LadderPublicationReply&>()))
        .WillByDefault(
            DoAll(SaveArg<0>(&sent_request), SetArgReferee<1>(reply)));
  }

  auto publish(std::string_view body) const -> LadderController::Result {
    return controller.publish_ladder(std::string{body});
  }

  NiceMock<http::mock::TradingAdminRequestReceiver> receiver;
  LadderControllerImpl controller;
  std::optional<protocol::LadderPublicationRequest> sent_request;

 private:
  auto SetUp() -> void override {
    middleware::bind_trading_admin_channel(
        std::shared_ptr<middleware::TradingAdminRequestReceiver>{
            std::addressof(receiver), [](auto* /*pointer*/) {}});
    reply_with(published_reply());
  }

  auto TearDown() -> void override {
    middleware::release_trading_admin_channel();
  }
};

TEST_F(HttpLadderController, SendsListingIdentificationAttributes) {
  std::ignore = publish(FullBody);

  ASSERT_THAT(
      sent_request,
      Optional(Field(&protocol::LadderPublicationRequest::instrument,
                     AllOf(Field(&InstrumentDescriptor::symbol,
                                 Optional(Eq(Symbol{"EUR/USD"}))),
                           Field(&InstrumentDescriptor::security_type,
                                 Optional(Eq(SecurityType::Option::FxSpot))),
                           Field(&InstrumentDescriptor::security_id,
                                 Optional(Eq(SecurityId{"EU0009652759"}))),
                           Field(&InstrumentDescriptor::security_id_source,
                                 Optional(Eq(SecurityIdSource::Option::Isin))),
                           Field(&InstrumentDescriptor::currency,
                                 Optional(Eq(Currency{"EUR"}))),
                           Field(&InstrumentDescriptor::security_exchange,
                                 Optional(Eq(SecurityExchange{"XOFF"})))))));
}

TEST_F(HttpLadderController, SendsPartyAsSingleInstrumentParty) {
  std::ignore = publish(FullBody);

  ASSERT_THAT(
      sent_request,
      Optional(
          Field(&protocol::LadderPublicationRequest::instrument,
                Field(&InstrumentDescriptor::parties,
                      ElementsAre(AllOf(
                          Property(&Party::party_id, Eq(PartyId{"LP1"})),
                          Property(&Party::role,
                                   Eq(PartyRole::Option::ExecutingFirm))))))));
}

TEST_F(HttpLadderController, SendsNoInstrumentPartyWhenPartyIsAbsent) {
  std::ignore = publish(body_with(R"("bids":[{"quantity":100,"price":1.1}])"));

  ASSERT_THAT(
      sent_request,
      Optional(Field(&protocol::LadderPublicationRequest::instrument,
                     Field(&InstrumentDescriptor::parties, IsEmpty()))));
}

TEST_F(HttpLadderController, SendsBidsAndAsksInRequestOrder) {
  std::ignore = publish(body_with(
      R"("bids":[{"quantity":100,"price":1.1},{"quantity":200,"price":1.2}],)"
      R"("asks":[{"quantity":300,"price":1.3}])"));

  ASSERT_THAT(
      sent_request,
      Optional(AllOf(
          Field(&protocol::LadderPublicationRequest::bids,
                ElementsAre(protocol::LadderLevel{.price = Price{1.1},
                                                  .quantity = Quantity{100}},
                            protocol::LadderLevel{.price = Price{1.2},
                                                  .quantity = Quantity{200}})),
          Field(&protocol::LadderPublicationRequest::asks,
                ElementsAre(protocol::LadderLevel{
                    .price = Price{1.3}, .quantity = Quantity{300}})))));
}

TEST_F(HttpLadderController, SendsOneSidedLadder) {
  std::ignore = publish(body_with(R"("bids":[{"quantity":100,"price":1.1}])"));

  ASSERT_THAT(
      sent_request,
      Optional(Field(&protocol::LadderPublicationRequest::asks, IsEmpty())));
}

TEST_F(HttpLadderController, IgnoresUnknownKeys) {
  const auto [code, body] = publish(body_with(
      R"("unknownKey":"value","bids":[{"quantity":100,"price":1.1}])"));

  ASSERT_EQ(code, Code::Created);
}

TEST_F(HttpLadderController, RejectsMalformedJson) {
  const auto [code, body] = publish(R"({"venueId": "current_venue")");

  ASSERT_EQ(code, Code::Bad_Request);
}

TEST_F(HttpLadderController, RejectsBodyWithoutVenueId) {
  const auto result = publish(body_without_venue());

  ASSERT_EQ(
      result,
      std::make_pair(Code::Bad_Request,
                     format_result_response(
                         "Bad request: missing required field `venueId'")));
}

TEST_F(HttpLadderController, RejectsEmptyVenueId) {
  const auto result = publish(R"({"venueId":"","symbol":"EUR/USD",)"
                              R"("bids":[{"quantity":100,"price":1.1}]})");

  ASSERT_EQ(
      result,
      std::make_pair(Code::Bad_Request,
                     format_result_response(
                         "Bad request: missing required field `venueId'")));
}

TEST_F(HttpLadderController, RejectsSecurityIdWithoutSecurityIdSource) {
  const auto result = publish(body_with(R"("securityId":"EU0009652759")"));

  ASSERT_EQ(result,
            std::make_pair(Code::Bad_Request,
                           format_result_response(
                               "Bad request: `securityIdSource' is required "
                               "when `securityId' is given")));
}

TEST_F(HttpLadderController, RejectsUnknownSecurityIdSource) {
  const auto [code, body] = publish(
      body_with(R"("securityId":"EU0009652759","securityIdSource":"ISI")"));

  ASSERT_EQ(code, Code::Bad_Request);
}

TEST_F(HttpLadderController, RejectsUnknownSecurityType) {
  const auto [code, body] = publish(body_with(R"("securityType":"FxSpot")"));

  ASSERT_EQ(code, Code::Bad_Request);
}

TEST_F(HttpLadderController, RejectsUnknownPartyRole) {
  const auto [code, body] =
      publish(body_with(R"("partyRole":"Unknown","partyId":"LP1")"));

  ASSERT_EQ(code, Code::Bad_Request);
}

TEST_F(HttpLadderController, RejectsPartyIdWithoutPartyRole) {
  const auto result = publish(body_with(R"("partyId":"LP1")"));

  ASSERT_EQ(result,
            std::make_pair(Code::Bad_Request,
                           format_result_response(
                               "Bad request: `partyId' and `partyRole' must "
                               "be given together")));
}

TEST_F(HttpLadderController, RejectsPartyRoleWithoutPartyId) {
  const auto result = publish(body_with(R"("partyRole":"ExecutingFirm")"));

  ASSERT_EQ(result,
            std::make_pair(Code::Bad_Request,
                           format_result_response(
                               "Bad request: `partyId' and `partyRole' must "
                               "be given together")));
}

TEST_F(HttpLadderController, RejectsSideWhichIsNotArray) {
  const auto [code, body] =
      publish(body_with(R"("bids":{"quantity":100,"price":1.1})"));

  ASSERT_EQ(code, Code::Bad_Request);
}

TEST_F(HttpLadderController, RejectsEntryWhichIsNotObject) {
  const auto [code, body] = publish(body_with(R"("asks":[1.1])"));

  ASSERT_EQ(code, Code::Bad_Request);
}

TEST_F(HttpLadderController, RejectsBidWithoutPrice) {
  const auto result = publish(body_with(R"("bids":[{"quantity":100}])"));

  ASSERT_EQ(result,
            std::make_pair(Code::Bad_Request,
                           format_result_response(
                               "Bad request: missing required field `price'")));
}

TEST_F(HttpLadderController, RejectsAskWithoutPrice) {
  const auto result = publish(body_with(R"("asks":[{"quantity":100}])"));

  ASSERT_EQ(result,
            std::make_pair(Code::Bad_Request,
                           format_result_response(
                               "Bad request: missing required field `price'")));
}

TEST_F(HttpLadderController, RejectsNullPriceAsMissing) {
  const auto result =
      publish(body_with(R"("bids":[{"quantity":100,"price":null}])"));

  ASSERT_EQ(result,
            std::make_pair(Code::Bad_Request,
                           format_result_response(
                               "Bad request: missing required field `price'")));
}

TEST_F(HttpLadderController, RejectsBidWithoutQuantity) {
  const auto result = publish(body_with(R"("bids":[{"price":1.1}])"));

  ASSERT_EQ(
      result,
      std::make_pair(Code::Bad_Request,
                     format_result_response(
                         "Bad request: missing required field `quantity'")));
}

TEST_F(HttpLadderController, RejectsAskWithoutQuantity) {
  const auto result = publish(body_with(R"("asks":[{"price":1.2}])"));

  ASSERT_EQ(
      result,
      std::make_pair(Code::Bad_Request,
                     format_result_response(
                         "Bad request: missing required field `quantity'")));
}

TEST_F(HttpLadderController, ReportsMissingPriceOfLevelWithoutBothFields) {
  const auto result = publish(body_with(R"("bids":[{}])"));

  ASSERT_EQ(result,
            std::make_pair(Code::Bad_Request,
                           format_result_response(
                               "Bad request: missing required field `price'")));
}

TEST_F(HttpLadderController, RejectsNonNumericPrice) {
  const auto [code, body] =
      publish(body_with(R"("bids":[{"quantity":100,"price":"1.1"}])"));

  ASSERT_EQ(code, Code::Bad_Request);
}

TEST_F(HttpLadderController, DoesNotSendRejectedBodyToTradingSystem) {
  EXPECT_CALL(receiver,
              process(A<const protocol::LadderPublicationRequest&>(),
                      A<protocol::LadderPublicationReply&>()))
      .Times(0);

  std::ignore = publish(body_without_venue());
}

TEST_F(HttpLadderController,
       RepliesInternalServerErrorWhenTradingSystemIsUnbound) {
  middleware::release_trading_admin_channel();

  const auto result = publish(FullBody);

  ASSERT_EQ(
      result,
      std::make_pair(Code::Internal_Server_Error,
                     format_result_response("Failed to process the request.")));
}

TEST_F(HttpLadderController,
       RepliesInternalServerErrorWhenTradingSystemDoesNotReply) {
  reply_with(protocol::LadderPublicationReply{});

  const auto result = publish(FullBody);

  ASSERT_EQ(
      result,
      std::make_pair(Code::Internal_Server_Error,
                     format_result_response("Failed to process the request.")));
}

TEST_F(HttpLadderController, RepliesNotFoundWhenListingIsNotFound) {
  reply_with(refused_reply(ReplyResult::ListingNotFound, "listing not found"));

  const auto result = publish(FullBody);

  ASSERT_EQ(result,
            std::make_pair(Code::Not_Found,
                           format_result_response(
                               "Failed to publish the Quote: listing not "
                               "found")));
}

TEST_F(HttpLadderController, RepliesConflictWhenListingIsAmbiguous) {
  reply_with(refused_reply(ReplyResult::AmbiguousListing,
                           "cannot resolve listing uniquely"));

  const auto result = publish(FullBody);

  ASSERT_EQ(result,
            std::make_pair(Code::Conflict,
                           format_result_response(
                               "Failed to publish the Quote: cannot resolve "
                               "listing uniquely")));
}

TEST_F(HttpLadderController, RepliesBadRequestWhenLadderIsInvalid) {
  reply_with(refused_reply(ReplyResult::InvalidRequest,
                           "bid price tick constraint violated"));

  const auto result = publish(FullBody);

  ASSERT_EQ(result,
            std::make_pair(Code::Bad_Request,
                           format_result_response(
                               "Failed to publish the Quote: bid price tick "
                               "constraint violated")));
}

TEST_F(HttpLadderController, RepliesCreatedWhenLadderIsPublished) {
  const auto [code, body] = publish(FullBody);

  ASSERT_EQ(code, Code::Created);
}

TEST_F(HttpLadderController, RepliesGeneratedQuoteIdOnly) {
  const auto [code, body] = publish(FullBody);

  ASSERT_EQ(body, R"({"quoteId":"QT-1"})");
}

struct HttpLadderControllerSecurityIdSource
    : public HttpLadderController,
      public WithParamInterface<
          std::pair<std::string_view, SecurityIdSource::Option>> {};

TEST_P(HttpLadderControllerSecurityIdSource, ResolvesSecurityIdSource) {
  const auto& [given, expected] = GetParam();

  std::ignore = publish(body_with(fmt::format(
      R"("securityId":"EU0009652759","securityIdSource":"{}")", given)));

  ASSERT_THAT(sent_request,
              Optional(Field(&protocol::LadderPublicationRequest::instrument,
                             Field(&InstrumentDescriptor::security_id_source,
                                   Optional(Eq(expected))))));
}

INSTANTIATE_TEST_SUITE_P(
    SecurityIdSourceNames,
    HttpLadderControllerSecurityIdSource,
    Values(std::make_pair("CUSIP", SecurityIdSource::Option::Cusip),
           std::make_pair("SEDOL", SecurityIdSource::Option::Sedol),
           std::make_pair("ISIN", SecurityIdSource::Option::Isin),
           std::make_pair("RIC", SecurityIdSource::Option::Ric),
           std::make_pair("ExchangeSymbol",
                          SecurityIdSource::Option::ExchangeSymbol),
           std::make_pair("BloombergSymbol",
                          SecurityIdSource::Option::BloombergSymbol)));

struct HttpLadderControllerPublicationVenueId : public HttpLadderController {
  auto venue_id_of(std::string_view body) const -> std::optional<std::string> {
    return controller.publication_venue_id(std::string{body});
  }
};

TEST_F(HttpLadderControllerPublicationVenueId,
       ReportsNoVenueIdOfMalformedJson) {
  ASSERT_THAT(venue_id_of(R"({"venueId": "other_venue")"), Eq(std::nullopt));
}

TEST_F(HttpLadderControllerPublicationVenueId,
       ReportsNoVenueIdOfBodyRejectedByUnmarshaller) {
  ASSERT_THAT(venue_id_of(fmt::format(R"({{"venueId":"{}","symbol":"EUR/USD",)"
                                      R"("securityId":"EU0009652759"}})",
                                      OtherVenue)),
              Eq(std::nullopt));
}

TEST_F(HttpLadderControllerPublicationVenueId, ReportsVenueIdOfValidBody) {
  ASSERT_THAT(venue_id_of(fmt::format(
                  R"({{"venueId":"{}","symbol":"EUR/USD"}})", OtherVenue)),
              Optional(Eq(std::string{OtherVenue})));
}

struct HttpLadderControllerCancellation : public HttpLadderController {
  using CancellationResult = protocol::LadderCancellationReply::Result;

  auto reply_to_cancellation_with(CancellationResult result) -> void {
    protocol::LadderCancellationReply reply;
    reply.result = result;
    ON_CALL(receiver,
            process(A<const protocol::LadderCancellationRequest&>(),
                    A<protocol::LadderCancellationReply&>()))
        .WillByDefault(
            DoAll(SaveArg<0>(&sent_cancellation), SetArgReferee<1>(reply)));
  }

  auto cancel() const -> LadderController::Result {
    return controller.cancel_ladder(LadderId{"QT-1"});
  }

  std::optional<protocol::LadderCancellationRequest> sent_cancellation;
};

TEST_F(HttpLadderControllerCancellation,
       RepliesInternalServerErrorWhenTradingSystemIsUnbound) {
  middleware::release_trading_admin_channel();

  const auto result = cancel();

  ASSERT_EQ(
      result,
      std::make_pair(Code::Internal_Server_Error,
                     format_result_response("Failed to process the request.")));
}

TEST_F(HttpLadderControllerCancellation, RepliesNotFoundWhenLadderIsNotFound) {
  reply_to_cancellation_with(CancellationResult::LadderNotFound);

  const auto result = cancel();

  ASSERT_EQ(result,
            std::make_pair(Code::Not_Found,
                           format_result_response(
                               "Failed to cancel the Quote: quote not found")));
}

TEST_F(HttpLadderControllerCancellation,
       RepliesNoContentWithEmptyBodyWhenLadderIsCancelled) {
  reply_to_cancellation_with(CancellationResult::Cancelled);

  const auto result = cancel();

  ASSERT_EQ(result, std::make_pair(Code::No_Content, std::string{}));
}

TEST_F(HttpLadderControllerCancellation, SendsLadderIdToTradingSystem) {
  reply_to_cancellation_with(CancellationResult::Cancelled);

  std::ignore = cancel();

  ASSERT_THAT(sent_cancellation,
              Optional(Field(&protocol::LadderCancellationRequest::ladder_id,
                             Eq(LadderId{"QT-1"}))));
}

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::http::test
