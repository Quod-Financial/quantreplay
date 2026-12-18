#include <fmt/format.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <httplib.h>
#include <pistache/endpoint.h>
#include <pistache/http_defs.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

#include "core/common/session_settings.hpp"
#include "data_layer/api/models/venue.hpp"
#include "ih/controllers/listing_controller.hpp"
#include "ih/current_venue.hpp"
#include "ih/data_bridge/operation_failure.hpp"
#include "ih/data_bridge/venue_listing_key.hpp"
#include "ih/endpoint.hpp"
#include "ih/processors/get_processor.hpp"
#include "ih/redirect/result.hpp"
#include "ih/router.hpp"
#include "ih/utils/response_formatters.hpp"
#include "middleware/channels/generator_admin_channel.hpp"
#include "middleware/routing/generator_admin_channel.hpp"
#include "mocks/config_provider.hpp"
#include "mocks/datasource_accessor.hpp"
#include "mocks/delete_processor.hpp"
#include "mocks/fix_session_controller.hpp"
#include "mocks/generator_admin_receiver.hpp"
#include "mocks/head_processor.hpp"
#include "mocks/listing_accessor.hpp"
#include "mocks/post_processor.hpp"
#include "mocks/put_processor.hpp"
#include "mocks/redirection_processor.hpp"
#include "mocks/venue_accessor.hpp"
#include "test_utils/processors.hpp"

namespace simulator::http::test {
namespace {

using ::testing::_;
using ::testing::A;
using ::testing::Eq;
using ::testing::Field;
using ::testing::Matcher;
using ::testing::NiceMock;
using ::testing::Pair;
using ::testing::Return;
using ::testing::ReturnRef;
using ::testing::Test;

class HttpGetProcessor : public ::testing::Test {
 protected:
  auto SetUp() -> void override {
    auto put_processor = std::make_shared<mock::PutProcessor>();
    auto post_processor = std::make_shared<mock::PostProcessor>();
    auto delete_processor = std::make_shared<mock::DeleteProcessor>();

    venue_accessor = std::make_shared<NiceMock<http::mock::VenueAccessor>>();
    auto listings = std::make_unique<NiceMock<http::mock::ListingAccessor>>();
    listing_accessor_ = listings.get();
    auto listing_controller = std::make_shared<ListingController>(
        std::move(listings),
        std::make_unique<NiceMock<http::mock::DatasourceAccessor>>(),
        venue_accessor);
    redirector = std::make_shared<mock::RedirectionProcessor>();
    config_provider = std::make_shared<NiceMock<http::mock::ConfigProvider>>();
    fix_session_controller =
        std::make_shared<NiceMock<http::mock::FixSessionController>>();

    ON_CALL(*config_provider, venue_start_time)
        .WillByDefault(ReturnRef(venue_start_time));
    ON_CALL(*config_provider, version).WillByDefault(ReturnRef(version));
    ON_CALL(*config_provider, session_settings)
        .WillByDefault(ReturnRef(session_settings));

    get_processor = std::make_shared<GetProcessorImpl>(
        venue_accessor,
        redirector,
        nullptr,
        std::move(listing_controller),
        nullptr,
        nullptr,
        nullptr,
        config_provider,
        CurrentVenue{.id = VenueName,
                     .app_controller = nullptr,
                     .fix_session_controller = fix_session_controller});

    router = std::make_unique<Router>(get_processor,
                                      std::make_shared<mock::HeadProcessor>(),
                                      std::move(post_processor),
                                      std::move(put_processor),
                                      std::move(delete_processor));
  }

  auto create_venue(std::string venue_id) -> data_layer::Venue {
    return data_layer::Venue::create(
        data_layer::Venue::Patch{}.with_venue_id(venue_id));
  }

  auto listing_accessor() -> NiceMock<http::mock::ListingAccessor>& {
    return *listing_accessor_;
  }

  static constexpr std::string MethodName{"GET"};
  static constexpr std::string VenueName{"current_venue"};
  static constexpr std::string OtherVenueName{"other_venue"};

  std::shared_ptr<NiceMock<http::mock::VenueAccessor>> venue_accessor;
  std::shared_ptr<mock::RedirectionProcessor> redirector;
  std::shared_ptr<NiceMock<http::mock::ConfigProvider>> config_provider;
  std::shared_ptr<NiceMock<http::mock::FixSessionController>>
      fix_session_controller;
  std::shared_ptr<GetProcessorImpl> get_processor;
  std::unique_ptr<Router> router;

  core::tz_us venue_start_time{std::chrono::microseconds(1773840208583000)};
  std::string version{"test-version"};
  std::vector<core::FixSessionSettings> session_settings{};

 private:
  NiceMock<http::mock::ListingAccessor>* listing_accessor_ = nullptr;
};

class HttpGetProcessorGetVenueStatus : public HttpGetProcessor {};

TEST_F(HttpGetProcessorGetVenueStatus, ChecksVenueFromRequest) {
  auto venue = create_venue(VenueName);

  EXPECT_CALL(*venue_accessor, select_single(Eq(VenueName)))
      .Times(1)
      .WillOnce(Return(venue));

  const auto request =
      util::make_request(MethodName, endpoint::VenueStatus + "/" + VenueName);
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetVenueStatus, DoesNotRedirectRequestIfVenueIsCurrent) {
  auto venue = create_venue(VenueName);

  ON_CALL(*venue_accessor, select_single(Eq(VenueName)))
      .WillByDefault(Return(venue));
  EXPECT_CALL(*redirector, redirect_to_venue).Times(0);

  const auto request =
      util::make_request(MethodName, endpoint::VenueStatus + "/" + VenueName);
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetVenueStatus, RedirectsRequestIfVenueIsNotCurrent) {
  auto venue = create_venue(OtherVenueName);

  ON_CALL(*venue_accessor, select_single(Eq(OtherVenueName)))
      .WillByDefault(Return(venue));
  EXPECT_CALL(*redirector, redirect_to_venue(Eq(OtherVenueName), _, _, _))
      .Times(1)
      .WillOnce(Return(redirect::Result(Pistache::Http::Code::Ok)));

  const auto request = util::make_request(
      MethodName, endpoint::VenueStatus + "/" + OtherVenueName);
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetVenueStatus, DoesNotRedirectRequestIfVenueNotFound) {
  const std::string venue_id{"some_other_venue"};
  auto select_single_error =
      tl::unexpected{data_bridge::Failure::ResponseCardinalityError};

  ON_CALL(*venue_accessor, select_single(Eq(venue_id)))
      .WillByDefault(Return(select_single_error));
  EXPECT_CALL(*redirector, redirect_to_venue).Times(0);

  const auto request =
      util::make_request(MethodName, endpoint::VenueStatus + "/" + venue_id);
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetVenueStatus,
       ChecksCurrentVenueIfRequestWithoutVenue) {
  auto venue = create_venue(VenueName);

  EXPECT_CALL(*venue_accessor, select_single(Eq(VenueName)))
      .Times(1)
      .WillOnce(Return(venue));
  EXPECT_CALL(*redirector, redirect_to_venue).Times(0);

  const auto request = util::make_request(MethodName, endpoint::VenueStatus);
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

class HttpGetProcessorGetAllVenueStatus : public HttpGetProcessor {};

TEST_F(HttpGetProcessorGetAllVenueStatus,
       DoesNotRedirectRequestToCurrentVenue) {
  std::vector<data_layer::Venue> venues{create_venue(VenueName)};

  ON_CALL(*venue_accessor, select_all).WillByDefault(Return(venues));
  EXPECT_CALL(*redirector, redirect_to_venue).Times(0);

  const auto request = util::make_request(MethodName, endpoint::AllVenueStatus);
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetAllVenueStatus, RedirectsRequestToOtherVenues) {
  std::vector<data_layer::Venue> venues = {create_venue(VenueName),
                                           create_venue("test_venue_name_2"),
                                           create_venue("test_venue_name_3")};

  ON_CALL(*venue_accessor, select_all).WillByDefault(Return(venues));
  EXPECT_CALL(*redirector, redirect_to_venue)
      .Times(2)
      .WillRepeatedly(Return(redirect::Result(Pistache::Http::Code::Ok)));

  const auto request = util::make_request(MethodName, endpoint::AllVenueStatus);
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

class HttpGetProcessorGetOrderGenStatus : public HttpGetProcessor {
 protected:
  auto SetUp() -> void override {
    HttpGetProcessor::SetUp();

    std::shared_ptr<middleware::GeneratorAdminRequestReceiver> receiver_pointer{
        std::addressof(receiver), [](auto* /*pointer*/) {}};
    middleware::bind_generator_admin_channel(receiver_pointer);
  }

  auto TearDown() -> void override {
    middleware::release_generator_admin_channel();
  }

  mock::GeneratorAdminRequestReceiver receiver;
};

TEST_F(HttpGetProcessorGetOrderGenStatus, HandlesRequestForCurrentVenue) {
  EXPECT_CALL(*redirector, redirect_to_venue).Times(0);
  EXPECT_CALL(receiver,
              process(A<const protocol::GenerationStatusRequest&>(),
                      A<protocol::GenerationStatusReply&>()))
      .Times(1);

  const auto request =
      util::make_request(MethodName, endpoint::GenStatus + "/" + VenueName);
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetOrderGenStatus,
       HandlesRequestForCurrentVenueIfRequestWithoutVenue) {
  EXPECT_CALL(*redirector, redirect_to_venue).Times(0);
  EXPECT_CALL(receiver,
              process(A<const protocol::GenerationStatusRequest&>(),
                      A<protocol::GenerationStatusReply&>()))
      .Times(1);

  const auto request = util::make_request(MethodName, endpoint::GenStatus);
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetOrderGenStatus, RedirectsWhenVenueIsDifferent) {
  EXPECT_CALL(*redirector, redirect_to_venue(Eq(OtherVenueName), _, _, _))
      .Times(1)
      .WillOnce(Return(redirect::Result(Pistache::Http::Code::Ok)));

  const auto request = util::make_request(
      MethodName, endpoint::GenStatus + "/" + OtherVenueName);
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

class HttpGetProcessorGetDataDictionaries : public HttpGetProcessor {
 protected:
  static auto make_data_dictionaries_path(std::string_view venue,
                                          std::string_view session)
      -> std::string {
    return fmt::format(
        "{}/{}/sessions/{}/dataDictionaries", endpoint::Venues, venue, session);
  }

  static constexpr std::string SessionId{"session_1"};

  std::vector<core::FixSessionSettings> sessions_with_match{
      core::FixSessionSettings{
          .heading = "SESSION",
          .id = SessionId,
          .settings = {{"DATADICTIONARY", "nonexistent_dictionary.xml"}}}};
};

TEST_F(HttpGetProcessorGetDataDictionaries,
       RedirectsRequestIfVenueIsNotCurrent) {
  EXPECT_CALL(*redirector, redirect_to_venue(Eq(OtherVenueName), _, _, _))
      .Times(1)
      .WillOnce(Return(redirect::Result(Pistache::Http::Code::Ok)));

  const auto request = util::make_request(
      MethodName, make_data_dictionaries_path(OtherVenueName, SessionId));
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetDataDictionaries,
       DoesNotRedirectRequestIfVenueIsCurrent) {
  EXPECT_CALL(*config_provider, session_settings)
      .WillRepeatedly(ReturnRef(session_settings));
  EXPECT_CALL(*redirector, redirect_to_venue).Times(0);

  const auto request = util::make_request(
      MethodName, make_data_dictionaries_path(VenueName, SessionId));
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetDataDictionaries,
       DecodesUrlEncodedVenueIdBeforeRedirect) {
  EXPECT_CALL(*redirector, redirect_to_venue(Eq(OtherVenueName), _, _, _))
      .Times(1)
      .WillOnce(Return(redirect::Result(Pistache::Http::Code::Ok)));

  const auto request = util::make_request(
      MethodName, make_data_dictionaries_path("other%5Fvenue", SessionId));
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetDataDictionaries,
       HandlesResolvableSessionForCurrentVenueWithoutPropagatingErrors) {
  EXPECT_CALL(*config_provider, session_settings)
      .WillRepeatedly(ReturnRef(sessions_with_match));
  EXPECT_CALL(*redirector, redirect_to_venue).Times(0);

  const auto request = util::make_request(
      MethodName, make_data_dictionaries_path(VenueName, SessionId));
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

class HttpGetProcessorGetVenueListings : public HttpGetProcessor {
 protected:
  auto SetUp() -> void override {
    HttpGetProcessor::SetUp();

    ON_CALL(*venue_accessor, select_single(_))
        .WillByDefault(Return(create_venue(OtherVenueName)));

    const auto not_found =
        tl::unexpected{data_bridge::Failure::ResponseCardinalityError};
    ON_CALL(listing_accessor(), select_single(A<std::uint64_t>()))
        .WillByDefault(Return(not_found));
    ON_CALL(listing_accessor(), select_single(A<const std::string&>()))
        .WillByDefault(Return(not_found));
    ON_CALL(listing_accessor(),
            select_single(A<const data_bridge::VenueListingKey&>()))
        .WillByDefault(Return(not_found));
  }

  static auto make_venue_listings_path(std::string_view venue) -> std::string {
    return fmt::format("{}/{}/listings", endpoint::Venues, venue);
  }

  static auto make_venue_listing_path(std::string_view venue,
                                      std::string_view symbol) -> std::string {
    return fmt::format("{}/{}/listings/{}", endpoint::Venues, venue, symbol);
  }
};

TEST_F(HttpGetProcessorGetVenueListings, SelectsAllListingsOfUrlDecodedVenue) {
  EXPECT_CALL(listing_accessor(), select_all_of_venue(Eq(OtherVenueName)));

  const auto request =
      util::make_request(MethodName, make_venue_listings_path("other%5Fvenue"));
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetVenueListings, SelectsListingOfUrlDecodedVenue) {
  EXPECT_CALL(
      listing_accessor(),
      select_single(Matcher<const data_bridge::VenueListingKey&>(
          Field(&data_bridge::VenueListingKey::venue_id, Eq(OtherVenueName)))));

  const auto request = util::make_request(
      MethodName, make_venue_listing_path("other%5Fvenue", "AAPL"));
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

TEST_F(HttpGetProcessorGetVenueListings, SelectsListingByUrlDecodedSymbol) {
  EXPECT_CALL(listing_accessor(),
              select_single(Matcher<const data_bridge::VenueListingKey&>(Field(
                  &data_bridge::VenueListingKey::symbol, Eq("EUR/USD")))));

  const auto request = util::make_request(
      MethodName, make_venue_listing_path(VenueName, "EUR%2FUSD"));
  auto response_writer = util::make_response_writer(*router);
  router->onRequest(request, std::move(response_writer.writer));
}

struct HttpGetProcessorReply : public Test {
  using Code = Pistache::Http::Code;

  explicit HttpGetProcessorReply(std::optional<CurrentVenue> venue)
      : current_venue{std::move(venue)} {}

  auto get(const std::string& target) const -> httplib::Result {
    httplib::Client client{"127.0.0.1", server.getPort()};
    return client.Get(target);
  }

  static auto make_venue(const std::string& venue_id) -> data_layer::Venue {
    return data_layer::Venue::create(
        data_layer::Venue::Patch{}.with_venue_id(venue_id));
  }

  static auto make_redirect_result(std::string body) -> redirect::Result {
    redirect::Result result{Code::Ok};
    result.set_body_content(std::move(body));
    return result;
  }

  static constexpr std::string OtherVenueName{"other_venue"};

  std::optional<CurrentVenue> current_venue;
  const core::tz_us start_time{std::chrono::microseconds(1773840208583000)};
  const std::string version{"test-version"};
  const std::vector<core::FixSessionSettings> session_settings;

  std::shared_ptr<NiceMock<http::mock::VenueAccessor>> venue_accessor =
      std::make_shared<NiceMock<http::mock::VenueAccessor>>();
  std::shared_ptr<NiceMock<mock::RedirectionProcessor>> redirector =
      std::make_shared<NiceMock<mock::RedirectionProcessor>>();
  std::shared_ptr<NiceMock<http::mock::ConfigProvider>> config_provider =
      std::make_shared<NiceMock<http::mock::ConfigProvider>>();
  NiceMock<mock::GeneratorAdminRequestReceiver> generator_receiver;
  Pistache::Http::Endpoint server{
      Pistache::Address{Pistache::Ipv4::loopback(), Pistache::Port{0}}};

 private:
  auto SetUp() -> void override {
    ON_CALL(*config_provider, venue_start_time)
        .WillByDefault(ReturnRef(start_time));
    ON_CALL(*config_provider, version).WillByDefault(ReturnRef(version));
    ON_CALL(*config_provider, session_settings)
        .WillByDefault(ReturnRef(session_settings));
    ON_CALL(*venue_accessor, select_single)
        .WillByDefault(Return(
            tl::unexpected{data_bridge::Failure::ResponseCardinalityError}));
    ON_CALL(*redirector, redirect_to_venue)
        .WillByDefault(Return(redirect::Result{Code::Ok}));

    middleware::bind_generator_admin_channel(
        std::shared_ptr<middleware::GeneratorAdminRequestReceiver>{
            std::addressof(generator_receiver), [](auto* /*pointer*/) {}});

    server.init(Pistache::Http::Endpoint::options().threads(1));
    server.setHandler(std::make_shared<Router>(
        std::make_shared<GetProcessorImpl>(venue_accessor,
                                           redirector,
                                           nullptr,
                                           nullptr,
                                           nullptr,
                                           nullptr,
                                           nullptr,
                                           config_provider,
                                           current_venue),
        std::make_shared<mock::HeadProcessor>(),
        std::make_shared<mock::PostProcessor>(),
        std::make_shared<mock::PutProcessor>(),
        std::make_shared<mock::DeleteProcessor>()));
    server.serveThreaded();
  }

  auto TearDown() -> void override {
    server.shutdown();
    middleware::release_generator_admin_channel();
  }
};

struct HttpGetProcessorOfAdminOnlyInstance : public HttpGetProcessorReply {
  HttpGetProcessorOfAdminOnlyInstance() : HttpGetProcessorReply{std::nullopt} {}
};

TEST_F(HttpGetProcessorOfAdminOnlyInstance,
       RespondsNotFoundToGenerationStatusRequestWithoutVenueId) {
  const auto response = get(endpoint::GenStatus);

  ASSERT_TRUE(response);
  ASSERT_THAT(std::make_pair(response->status, response->body),
              Pair(static_cast<int>(Code::Not_Found),
                   format_venue_required_response()));
}

TEST_F(HttpGetProcessorOfAdminOnlyInstance,
       DoesNotRequestGenerationStatusWithoutVenueId) {
  EXPECT_CALL(generator_receiver,
              process(A<const protocol::GenerationStatusRequest&>(), _))
      .Times(0);
  EXPECT_CALL(*redirector, redirect_to_venue).Times(0);

  get(endpoint::GenStatus);
}

TEST_F(HttpGetProcessorOfAdminOnlyInstance,
       RedirectsGenerationStatusRequestWithVenueId) {
  EXPECT_CALL(*redirector, redirect_to_venue(Eq(OtherVenueName), _, _, _));

  get(endpoint::GenStatus + "/" + OtherVenueName);
}

TEST_F(HttpGetProcessorOfAdminOnlyInstance,
       RespondsWithOwnStatusToVenueStatusRequestWithoutVenueId) {
  const auto response = get(endpoint::VenueStatus);

  ASSERT_TRUE(response);
  ASSERT_THAT(std::make_pair(response->status, response->body),
              Pair(static_cast<int>(Code::Ok),
                   format_admin_only_instance_status(*config_provider)));
}

TEST_F(
    HttpGetProcessorOfAdminOnlyInstance,
    RespondsServiceUnavailableToAllVenueStatusRequestIfVenuesAreNotSelected) {
  ON_CALL(*venue_accessor, select_all)
      .WillByDefault(Return(
          tl::unexpected{data_bridge::Failure::DatabaseConnectionError}));

  const auto response = get(endpoint::AllVenueStatus);

  ASSERT_TRUE(response);
  ASSERT_THAT(std::make_pair(response->status, response->body),
              Pair(static_cast<int>(Code::Service_Unavailable),
                   R"({"result":"failed to select venues"})"));
}

TEST_F(HttpGetProcessorOfAdminOnlyInstance,
       ListsOwnStatusBeforeDatabaseVenuesInAllVenueStatus) {
  ON_CALL(*venue_accessor, select_all)
      .WillByDefault(
          Return(std::vector{make_venue("venue_a"), make_venue("venue_b")}));
  ON_CALL(*redirector, redirect_to_venue(Eq("venue_a"), _, _, _))
      .WillByDefault(Return(make_redirect_result(R"({"id":"venue_a"})")));
  ON_CALL(*redirector, redirect_to_venue(Eq("venue_b"), _, _, _))
      .WillByDefault(Return(make_redirect_result(R"({"id":"venue_b"})")));

  const auto response = get(endpoint::AllVenueStatus);

  ASSERT_TRUE(response);
  ASSERT_THAT(std::make_pair(response->status, response->body),
              Pair(static_cast<int>(Code::Ok),
                   R"({"venuestatus": [)" +
                       format_admin_only_instance_status(*config_provider) +
                       R"(,{"id":"venue_a"},{"id":"venue_b"}]})"));
}

TEST_F(HttpGetProcessorOfAdminOnlyInstance, RedirectsDataDictionariesRequest) {
  EXPECT_CALL(*redirector, redirect_to_venue(Eq(OtherVenueName), _, _, _));

  get(fmt::format("{}/{}/sessions/session_1/dataDictionaries",
                  endpoint::Venues,
                  OtherVenueName));
}

struct HttpGetProcessorOfVenueInstance : public HttpGetProcessorReply {
  HttpGetProcessorOfVenueInstance()
      : HttpGetProcessorReply{util::make_current_venue("current_venue")} {}
};

TEST_F(HttpGetProcessorOfVenueInstance,
       ListsOnlyDatabaseVenuesInAllVenueStatus) {
  ON_CALL(*venue_accessor, select_all)
      .WillByDefault(Return(std::vector{make_venue("other_venue")}));
  ON_CALL(*redirector, redirect_to_venue(Eq("other_venue"), _, _, _))
      .WillByDefault(Return(make_redirect_result(R"({"id":"other_venue"})")));

  const auto response = get(endpoint::AllVenueStatus);

  ASSERT_TRUE(response);
  ASSERT_THAT(std::make_pair(response->status, response->body),
              Pair(static_cast<int>(Code::Ok),
                   R"({"venuestatus": [{"id":"other_venue"}]})"));
}

}  // namespace
}  // namespace simulator::http::test
