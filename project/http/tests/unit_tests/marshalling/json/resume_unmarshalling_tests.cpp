#include <gmock/gmock.h>

#include <chrono>
#include <stdexcept>
#include <string>
#include <string_view>

#include "ih/marshalling/json/resume.hpp"
#include "protocol/admin/trading_phase.hpp"

namespace simulator::http::json::test {
namespace {

using namespace ::testing;  // NOLINT
using namespace std::chrono_literals;

// NOLINTBEGIN(*magic-numbers*)

using Auction = protocol::ResumePhaseRequest::Auction;

struct HttpMarshallingJsonResume : public Test {
  protocol::ResumePhaseRequest request;
};

TEST_F(HttpMarshallingJsonResume, ThrowsExceptionOnNonObjectBody) {
  ASSERT_THAT([&] { ResumeUnmarshaller::unmarshall("[true]", request); },
              ThrowsMessage<std::runtime_error>(
                  StrEq("failed to parse Resume JSON object")));
}

TEST_F(HttpMarshallingJsonResume, ThrowsExceptionOnNonBooleanAuction) {
  ASSERT_THAT(
      [&] {
        ResumeUnmarshaller::unmarshall(R"({"auction": "true"})", request);
      },
      ThrowsMessage<std::invalid_argument>(
          StrEq(R"("auction" must be a boolean)")));
}

TEST_F(HttpMarshallingJsonResume, ThrowsExceptionOnAuctionWithoutEndTime) {
  ASSERT_THAT(
      [&] { ResumeUnmarshaller::unmarshall(R"({"auction": true})", request); },
      ThrowsMessage<std::invalid_argument>(
          StrEq(R"(missing required field "auctionEndTime")")));
}

TEST_F(HttpMarshallingJsonResume, UnmarshallsEmptyObjectAsPlainResume) {
  ResumeUnmarshaller::unmarshall("{}", request);

  ASSERT_EQ(request.auction, std::nullopt);
}

TEST_F(HttpMarshallingJsonResume, UnmarshallsFalseAuctionAsPlainResume) {
  ResumeUnmarshaller::unmarshall(R"({"auction": false})", request);

  ASSERT_EQ(request.auction, std::nullopt);
}

TEST_F(HttpMarshallingJsonResume, UnmarshallsAuctionWithEndTimeInHoursMinutes) {
  ResumeUnmarshaller::unmarshall(
      R"({"auction": true, "auctionEndTime": "13:45", "auctionEndTimeRange": 5})",
      request);

  ASSERT_THAT(
      request.auction,
      Optional(Auction{.end_time = 13h + 45min, .end_time_range = 5min}));
}

TEST_F(HttpMarshallingJsonResume,
       UnmarshallsAuctionWithEndTimeInHoursMinutesSeconds) {
  ResumeUnmarshaller::unmarshall(
      R"({"auction": true, "auctionEndTime": "13:45:30", "auctionEndTimeRange": 5})",
      request);

  ASSERT_THAT(
      request.auction,
      Optional(Auction{.end_time = 13h + 45min + 30s, .end_time_range = 5min}));
}

TEST_F(HttpMarshallingJsonResume, UnmarshallsAuctionWithoutEndTimeRangeAsZero) {
  ResumeUnmarshaller::unmarshall(
      R"({"auction": true, "auctionEndTime": "13:45"})", request);

  ASSERT_THAT(
      request.auction,
      Optional(Auction{.end_time = 13h + 45min, .end_time_range = 0min}));
}

TEST_F(HttpMarshallingJsonResume, UnmarshallsAuctionWithZeroEndTimeRange) {
  ResumeUnmarshaller::unmarshall(
      R"({"auction": true, "auctionEndTime": "13:45", "auctionEndTimeRange": 0})",
      request);

  ASSERT_THAT(
      request.auction,
      Optional(Auction{.end_time = 13h + 45min, .end_time_range = 0min}));
}

TEST_F(HttpMarshallingJsonResume, UnmarshallsAuctionWithEndTimeAtMidnight) {
  ResumeUnmarshaller::unmarshall(
      R"({"auction": true, "auctionEndTime": "24:00"})", request);

  ASSERT_THAT(request.auction, Optional(Field(&Auction::end_time, Eq(24h))));
}

struct HttpMarshallingJsonResumeMalformedEndTime
    : public TestWithParam<std::string_view> {
  protocol::ResumePhaseRequest request;
};

TEST_P(HttpMarshallingJsonResumeMalformedEndTime, ThrowsException) {
  const std::string json =
      R"({"auction": true, "auctionEndTime": )" + std::string{GetParam()} + "}";

  ASSERT_THAT(
      [&] { ResumeUnmarshaller::unmarshall(json, request); },
      ThrowsMessage<std::invalid_argument>(StrEq(
          R"("auctionEndTime" must be a time of day in HH:MM or HH:MM:SS )"
          "format, not later than 24:00")));
}

// clang-format off
INSTANTIATE_TEST_SUITE_P(HttpMarshallingJsonResume,
                         HttpMarshallingJsonResumeMalformedEndTime,
                         Values(R"(1345)",
                                R"("1:45")",
                                R"("13:5")",
                                R"("13:45:3")",
                                R"("13-45")",
                                R"("13:45 ")",
                                R"("1a:45")",
                                R"("13:60")",
                                R"("13:45:60")",
                                R"("24:01")"));
// clang-format on

struct HttpMarshallingJsonResumeMalformedEndTimeRange
    : public TestWithParam<std::string_view> {
  protocol::ResumePhaseRequest request;
};

TEST_P(HttpMarshallingJsonResumeMalformedEndTimeRange, ThrowsException) {
  const std::string json =
      R"({"auction": true, "auctionEndTime": "13:45", "auctionEndTimeRange": )" +
      std::string{GetParam()} + "}";

  ASSERT_THAT(
      [&] { ResumeUnmarshaller::unmarshall(json, request); },
      ThrowsMessage<std::invalid_argument>(StrEq(
          R"("auctionEndTimeRange" must be a non-negative integer number of )"
          "minutes")));
}

INSTANTIATE_TEST_SUITE_P(HttpMarshallingJsonResume,
                         HttpMarshallingJsonResumeMalformedEndTimeRange,
                         Values(R"(-1)", R"(1.5)"));

struct HttpMarshallingJsonResumeEndFieldsWithoutAuction
    : public TestWithParam<std::string_view> {
  protocol::ResumePhaseRequest request;
};

TEST_P(HttpMarshallingJsonResumeEndFieldsWithoutAuction, ThrowsException) {
  ASSERT_THAT(
      [&] { ResumeUnmarshaller::unmarshall(GetParam(), request); },
      ThrowsMessage<std::invalid_argument>(StrEq(
          R"("auctionEndTime" and "auctionEndTimeRange" are allowed only )"
          R"(when "auction" is true)")));
}

// clang-format off
INSTANTIATE_TEST_SUITE_P(
    HttpMarshallingJsonResume,
    HttpMarshallingJsonResumeEndFieldsWithoutAuction,
    Values(R"({"auctionEndTime": "13:45"})",
           R"({"auctionEndTimeRange": 5})",
           R"({"auction": false, "auctionEndTime": "13:45"})",
           R"({"auction": false, "auctionEndTimeRange": 5})"));
// clang-format on

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::http::json::test
