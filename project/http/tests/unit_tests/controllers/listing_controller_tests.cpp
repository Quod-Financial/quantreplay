#include <gmock/gmock.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

#include "data_layer/api/models/datasource.hpp"
#include "data_layer/api/models/listing.hpp"
#include "data_layer/api/models/listing_random_price_source.hpp"
#include "data_layer/api/models/price_tick_range.hpp"
#include "data_layer/api/models/venue.hpp"
#include "ih/controllers/listing_controller.hpp"
#include "ih/data_bridge/operation_failure.hpp"
#include "ih/data_bridge/venue_listing_key.hpp"
#include "ih/marshalling/json/listing.hpp"
#include "tests/mocks/datasource_accessor.hpp"
#include "tests/mocks/listing_accessor.hpp"
#include "tests/mocks/venue_accessor.hpp"
#include "tests/test_utils/matchers.hpp"
#include "tests/test_utils/utils.hpp"

namespace simulator::http::test {
namespace {

using namespace ::testing;  // NOLINT
using json::test::is_price_tick_range_patch;

// NOLINTBEGIN(*magic-numbers*)

[[nodiscard]]
auto make_stored_listing() -> data_layer::Listing {
  using data_layer::Listing;
  return Listing::create(
      Listing::Patch{}
          .with_symbol("AAPL")
          .with_venue_id("LSE")
          .with_engine_type(Listing::EngineType::Matching)
          .with_random_price_source(
              data_layer::ListingRandomPriceSource::Patch{}.with_symbol("MSFT"))
          .with_price_tick_range(
              data_layer::PriceTickRange::Patch{}.with_tick_size(0.01)),
      42);
}

struct HttpListingControllerRandomPriceSource : public Test {
  using Code = Pistache::Http::Code;
  using Listing = data_layer::Listing;
  using Datasource = data_layer::Datasource;

  HttpListingControllerRandomPriceSource() {
    auto listings = std::make_unique<NiceMock<mock::ListingAccessor>>();
    auto datasources = std::make_unique<NiceMock<mock::DatasourceAccessor>>();
    listings_ = listings.get();
    datasources_ = datasources.get();
    controller = std::make_unique<ListingController>(
        std::move(listings),
        std::move(datasources),
        std::make_shared<NiceMock<mock::VenueAccessor>>());
  }

  auto listings() -> NiceMock<mock::ListingAccessor>& { return *listings_; }

  auto datasources() -> NiceMock<mock::DatasourceAccessor>& {
    return *datasources_;
  }

  static auto make_datasource(Datasource::Format format,
                              const std::string& venue_id) -> Datasource {
    auto patch = Datasource::Patch{}
                     .with_name("feed")
                     .with_venue_id(venue_id)
                     .with_connection("connection")
                     .with_format(format)
                     .with_type(Datasource::Type::OrderBook);
    return Datasource::create(std::move(patch), DatasourceId);
  }

  static auto make_fix_datasource() -> Datasource {
    return make_datasource(Datasource::Format::Fix, std::string{VenueId});
  }

  static auto make_listing(Listing::Patch patch) -> Listing {
    return Listing::create(patch.with_venue_id(std::string{VenueId})
                               .with_engine_type(Listing::EngineType::Matching),
                           42);
  }

  constexpr static std::uint64_t DatasourceId{24};
  constexpr static std::uint64_t OtherDatasourceId{25};
  constexpr static std::string_view VenueId{"LSE"};

  std::unique_ptr<ListingController> controller;

 private:
  NiceMock<mock::ListingAccessor>* listings_ = nullptr;
  NiceMock<mock::DatasourceAccessor>* datasources_ = nullptr;
};

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsInsertWithUnknownDatasource) {
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(tl::unexpected{data_bridge::FailureInfo{
          data_bridge::Failure::ResponseCardinalityError, {}}}));
  EXPECT_CALL(listings(), add).Times(0);

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content,
              HasSubstr("datasourceId `24' does not refer to an "
                        "existing datasource"));
}

TEST_F(HttpListingControllerRandomPriceSource,
       ReportsFailureIfDatasourceCanNotBeSelectedOnInsert) {
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(tl::unexpected{data_bridge::FailureInfo{
          data_bridge::Failure::DatabaseConnectionError, {}}}));
  EXPECT_CALL(listings(), add).Times(0);

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Internal_Server_Error);
}

TEST_F(HttpListingControllerRandomPriceSource,
       InsertsListingWithCsvDatasourceOfItsVenue) {
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(
          make_datasource(Datasource::Format::Csv, std::string{VenueId})));
  EXPECT_CALL(listings(), add).WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Created);
}

TEST_F(HttpListingControllerRandomPriceSource,
       InsertsListingWithPostgresDatasourceOfItsVenue) {
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(
          make_datasource(Datasource::Format::Postgres, std::string{VenueId})));
  EXPECT_CALL(listings(), add).WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Created);
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsInsertWithDatasourceOfAnotherVenue) {
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(make_datasource(Datasource::Format::Fix, "XETRA")));
  EXPECT_CALL(listings(), add).Times(0);

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content,
              HasSubstr("must refer to a datasource on the `LSE' venue"));
}

TEST_F(HttpListingControllerRandomPriceSource,
       InsertsListingWithFixDatasourceOfItsVenue) {
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(make_fix_datasource()));
  EXPECT_CALL(listings(), add).WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Created);
}

TEST_F(HttpListingControllerRandomPriceSource,
       InsertsListingWithoutRandomPriceSourcesSpecified) {
  EXPECT_CALL(datasources(), select_single).Times(0);
  EXPECT_CALL(listings(), add).WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching","symbol":"AAPL"})");

  EXPECT_EQ(code, Code::Created);
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsUpdateWithUnknownDatasource) {
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(Listing::Patch{})));
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(tl::unexpected{data_bridge::FailureInfo{
          data_bridge::Failure::ResponseCardinalityError, {}}}));
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] = controller->update_listing(
      "AAPL",
      R"({"randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content,
              HasSubstr("datasourceId `24' does not refer to an "
                        "existing datasource"));
}

TEST_F(HttpListingControllerRandomPriceSource,
       ReportsFailureIfDatasourceCanNotBeSelectedOnUpdate) {
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(Listing::Patch{})));
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(tl::unexpected{data_bridge::FailureInfo{
          data_bridge::Failure::DatabaseConnectionError, {}}}));
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] = controller->update_listing(
      "AAPL",
      R"({"randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Internal_Server_Error);
}

TEST_F(HttpListingControllerRandomPriceSource,
       ReportsFailureIfListingCanNotBeSelectedOnUpdate) {
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::DatabaseConnectionError}));
  EXPECT_CALL(datasources(), select_single).Times(0);
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] = controller->update_listing(
      "AAPL",
      R"({"randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Internal_Server_Error);
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsUpdateOfAbsentListingWithRandomPriceSourcesSpecified) {
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::ResponseCardinalityError}));
  EXPECT_CALL(datasources(), select_single).Times(0);
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] = controller->update_listing(
      "AAPL",
      R"({"randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Not_Found);
}

TEST_F(HttpListingControllerRandomPriceSource,
       UpdatesListingWithCsvDatasourceOfItsVenue) {
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(Listing::Patch{})));
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(
          make_datasource(Datasource::Format::Csv, std::string{VenueId})));
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->update_listing(
      "AAPL",
      R"({"randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Ok);
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsUpdateWithDatasourceOfAnotherVenue) {
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(Listing::Patch{})));
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(make_datasource(Datasource::Format::Fix, "XETRA")));
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] = controller->update_listing(
      "AAPL",
      R"({"randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content,
              HasSubstr("must refer to a datasource on the `LSE' venue"));
}

TEST_F(HttpListingControllerRandomPriceSource,
       UpdatesListingWithFixDatasourceOfItsVenue) {
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(Listing::Patch{})));
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(make_fix_datasource()));
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->update_listing(
      "AAPL",
      R"({"randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Ok);
}

TEST_F(HttpListingControllerRandomPriceSource,
       UpdatesListingWithoutRandomPriceSourcesSpecified) {
  EXPECT_CALL(listings(), select_single(Matcher<const std::string&>(_)))
      .Times(0);
  EXPECT_CALL(datasources(), select_single).Times(0);
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_stored_listing()));

  const auto [code, content] =
      controller->update_listing("AAPL", R"({"enabled":false})");

  EXPECT_EQ(code, Code::Ok);
}

TEST_F(HttpListingControllerRandomPriceSource,
       InsertsListingWithEmptyRandomPriceSources) {
  EXPECT_CALL(datasources(), select_single).Times(0);
  EXPECT_CALL(listings(), add).WillOnce(Return(make_stored_listing()));

  const auto [code, content] =
      controller->insert_listing(R"({"venueId":"LSE","engineType":"Matching",)"
                                 R"("randomPriceSources":[]})");

  EXPECT_EQ(code, Code::Created);
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsInsertWhenAnyRandomPriceSourceRefersToDatasourceOfAnotherVenue) {
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .Times(AtMost(1))
      .WillRepeatedly(Return(make_fix_datasource()));
  EXPECT_CALL(datasources(), select_single(Eq(OtherDatasourceId)))
      .WillOnce(Return(make_datasource(Datasource::Format::Fix, "XETRA")));
  EXPECT_CALL(listings(), add).Times(0);

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"},)"
      R"({"datasourceId":25,"symbol":"AAPL.N"}]})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content,
              HasSubstr("must refer to a datasource on the `LSE' venue"));
}

TEST_F(HttpListingControllerRandomPriceSource,
       InsertsListingWithSeveralFixDatasourcesOfItsVenue) {
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(make_fix_datasource()));
  EXPECT_CALL(datasources(), select_single(Eq(OtherDatasourceId)))
      .WillOnce(Return(make_fix_datasource()));
  EXPECT_CALL(listings(), add).WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"},)"
      R"({"datasourceId":25,"symbol":"AAPL.N"}]})");

  EXPECT_EQ(code, Code::Created);
}

TEST_F(HttpListingControllerRandomPriceSource,
       SelectsDatasourceReferencedBySeveralRandomPriceSourcesOnce) {
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .Times(1)
      .WillOnce(Return(make_fix_datasource()));
  EXPECT_CALL(listings(), add).WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"},)"
      R"({"datasourceId":24,"symbol":"AAPL.N"}]})");

  EXPECT_EQ(code, Code::Created);
}

TEST_F(HttpListingControllerRandomPriceSource,
       InsertsListingWithLocalVenueSource) {
  EXPECT_CALL(datasources(), select_single).Times(0);
  EXPECT_CALL(listings(), add).WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":null,"symbol":"MSFT"}]})");

  EXPECT_EQ(code, Code::Created);
}

TEST_F(HttpListingControllerRandomPriceSource,
       UpdatesListingWithLocalVenueSource) {
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(Listing::Patch{})));
  EXPECT_CALL(datasources(), select_single).Times(0);
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->update_listing(
      "AAPL",
      R"({"randomPriceSources":[{"datasourceId":null,"symbol":"MSFT"}]})");

  EXPECT_EQ(code, Code::Ok);
}

TEST_F(HttpListingControllerRandomPriceSource,
       InsertsListingWithLocalVenueSourceAndDatasourceOfItsVenue) {
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(make_fix_datasource()));
  EXPECT_CALL(listings(), add).WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":null,"symbol":"MSFT"},)"
      R"({"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Created);
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsInsertWithLocalVenueSourceWithoutSymbol) {
  EXPECT_CALL(listings(), add).Times(0);

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":null}]})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content,
              HasSubstr("symbol of a random price source must not be empty"));
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsInsertWithEmptyDatasourceSymbol) {
  EXPECT_CALL(listings(), add).Times(0);

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching",)"
      R"("randomPriceSources":[{"datasourceId":24,"symbol":""}]})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content,
              HasSubstr("symbol of a random price source must not be empty"));
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsInsertWithLocalVenueSourceOfListingOwnSymbol) {
  EXPECT_CALL(listings(), add).Times(0);

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching","symbol":"MSFT",)"
      R"("randomPriceSources":[{"datasourceId":null,"symbol":"MSFT"}]})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content, HasSubstr("must not refer to the listing itself"));
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsUpdateWithLocalVenueSourceOfCurrentListingSymbol) {
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(Listing::Patch{}.with_symbol("AAPL"))));
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] = controller->update_listing(
      "AAPL",
      R"({"randomPriceSources":[{"datasourceId":null,"symbol":"AAPL"}]})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content, HasSubstr("must not refer to the listing itself"));
}

TEST_F(HttpListingControllerRandomPriceSource,
       UpdatesListingWithLocalVenueSourceOfItsNewSymbol) {
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(Listing::Patch{}.with_symbol("AAPL"))));
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->update_listing(
      "AAPL",
      R"({"symbol":"MSFT",)"
      R"("randomPriceSources":[{"datasourceId":null,"symbol":"AAPL"}]})");

  EXPECT_EQ(code, Code::Ok);
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsRenameToSymbolOfStoredLocalVenueSource) {
  auto stored = Listing::Patch{}.with_symbol("AAPL");
  stored.with_random_price_source(
      data_layer::ListingRandomPriceSource::Patch{}.with_symbol("MSFT"));
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(std::move(stored))));
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] =
      controller->update_listing("AAPL", R"({"symbol":"MSFT"})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content, HasSubstr("can not take the `MSFT' symbol"));
}

TEST_F(HttpListingControllerRandomPriceSource,
       RenamesListingToSymbolOfStoredDatasourceSource) {
  auto stored = Listing::Patch{}.with_symbol("AAPL");
  stored.with_random_price_source(
      data_layer::ListingRandomPriceSource::Patch{}
          .with_datasource_id(DatasourceId)
          .with_symbol("MSFT"));
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(std::move(stored))));
  EXPECT_CALL(datasources(), select_single).Times(0);
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_stored_listing()));

  const auto [code, content] =
      controller->update_listing("AAPL", R"({"symbol":"MSFT"})");

  EXPECT_EQ(code, Code::Ok);
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsVenueMoveAwayFromStoredDatasourceVenue) {
  auto stored = Listing::Patch{}.with_symbol("AAPL");
  stored.with_random_price_source(
      data_layer::ListingRandomPriceSource::Patch{}
          .with_datasource_id(DatasourceId)
          .with_symbol("AAPL.OQ"));
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(std::move(stored))));
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(make_fix_datasource()));
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] =
      controller->update_listing("AAPL", R"({"venueId":"XETRA"})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content,
              HasSubstr("can not move to the `XETRA' venue while its random "
                        "price source refers to the datasource `24'"));
}

TEST_F(HttpListingControllerRandomPriceSource,
       MovesListingWithOnlyLocalVenueSourcesToAnotherVenue) {
  auto stored = Listing::Patch{}.with_symbol("AAPL");
  stored.with_random_price_source(
      data_layer::ListingRandomPriceSource::Patch{}.with_symbol("MSFT"));
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(std::move(stored))));
  EXPECT_CALL(datasources(), select_single).Times(0);
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_stored_listing()));

  const auto [code, content] =
      controller->update_listing("AAPL", R"({"venueId":"XETRA"})");

  EXPECT_EQ(code, Code::Ok);
}

TEST_F(HttpListingControllerRandomPriceSource,
       KeepsStoredSourcesUncheckedWhenPatchRepeatsVenue) {
  auto stored = Listing::Patch{}.with_symbol("AAPL");
  stored.with_random_price_source(
      data_layer::ListingRandomPriceSource::Patch{}
          .with_datasource_id(DatasourceId)
          .with_symbol("AAPL.OQ"));
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(std::move(stored))));
  EXPECT_CALL(datasources(), select_single).Times(0);
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->update_listing(
      "AAPL", R"({"venueId":"LSE","enabled":false})");

  EXPECT_EQ(code, Code::Ok);
}

TEST_F(HttpListingControllerRandomPriceSource,
       RejectsVenueMoveWithDatasourceOfPreviousVenue) {
  EXPECT_CALL(listings(),
              select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_listing(Listing::Patch{}.with_symbol("AAPL"))));
  EXPECT_CALL(datasources(), select_single(Eq(DatasourceId)))
      .WillOnce(Return(make_fix_datasource()));
  EXPECT_CALL(listings(), update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] = controller->update_listing(
      "AAPL",
      R"({"venueId":"XETRA",)"
      R"("randomPriceSources":[{"datasourceId":24,"symbol":"AAPL.OQ"}]})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_THAT(content,
              HasSubstr("must refer to a datasource on the `XETRA' venue"));
}

struct HttpListingControllerEngineType : public Test {
  using Code = Pistache::Http::Code;

  HttpListingControllerEngineType() {
    auto accessor = std::make_unique<NiceMock<mock::ListingAccessor>>();
    listings = accessor.get();
    controller = std::make_unique<ListingController>(
        std::move(accessor),
        std::make_unique<NiceMock<mock::DatasourceAccessor>>(),
        std::make_shared<NiceMock<mock::VenueAccessor>>());
  }

  NiceMock<mock::ListingAccessor>* listings = nullptr;
  std::unique_ptr<ListingController> controller;
};

TEST_F(HttpListingControllerEngineType, RejectsInsertWithoutEngineType) {
  EXPECT_CALL(*listings, add).Times(0);

  const auto [code, content] =
      controller->insert_listing(R"({"venueId":"LSE","symbol":"AAPL"})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_EQ(content,
            R"({"result":"engineType is required for a new listing"})");
}

TEST_F(HttpListingControllerEngineType, RejectsInsertWithNullEngineType) {
  EXPECT_CALL(*listings, add).Times(0);

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":null,"symbol":"AAPL"})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_EQ(content,
            R"({"result":"engineType is required for a new listing"})");
}

TEST_F(HttpListingControllerEngineType, InsertsListingWithEngineType) {
  EXPECT_CALL(*listings, add).WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Quoting","symbol":"AAPL"})");

  EXPECT_EQ(code, Code::Created);
}

struct HttpListingControllerPriceTickRanges : public Test {
  using Code = Pistache::Http::Code;
  using Listing = data_layer::Listing;

  HttpListingControllerPriceTickRanges() {
    auto accessor = std::make_unique<NiceMock<mock::ListingAccessor>>();
    listings = accessor.get();
    controller = std::make_unique<ListingController>(
        std::move(accessor),
        std::make_unique<NiceMock<mock::DatasourceAccessor>>(),
        std::make_shared<NiceMock<mock::VenueAccessor>>());
  }

  static auto insert_body(std::string_view price_tick_ranges) -> std::string {
    return std::string{R"({"venueId":"LSE","engineType":"Matching",)"}
        .append(R"("priceTickRanges":)")
        .append(price_tick_ranges)
        .append("}");
  }

  static auto update_body(std::string_view price_tick_ranges) -> std::string {
    return std::string{R"({"priceTickRanges":)"}
        .append(price_tick_ranges)
        .append("}");
  }

  template <typename RangesMatcher>
  static auto has_price_tick_ranges(const RangesMatcher& ranges) {
    return Property("price_tick_ranges",
                    &Listing::Patch::price_tick_ranges,
                    Optional(ranges));
  }

  constexpr static std::string_view TickSizeRequired{
      R"({"result":"tickSize is required for an entry of priceTickRanges"})"};
  constexpr static std::string_view SeveralRangesWithoutUpperLimit{
      R"({"result":"priceTickRanges must not contain more than one entry )"
      R"(without upperLimit"})"};

  NiceMock<mock::ListingAccessor>* listings = nullptr;
  std::unique_ptr<ListingController> controller;
};

TEST_F(HttpListingControllerPriceTickRanges,
       RejectsInsertWithPriceTickRangeWithoutTickSize) {
  EXPECT_CALL(*listings, add).Times(0);

  const auto [code, content] = controller->insert_listing(
      insert_body(R"([{"tickSize":0.01,"upperLimit":10},{"upperLimit":20}])"));

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_EQ(content, TickSizeRequired);
}

TEST_F(HttpListingControllerPriceTickRanges,
       RejectsInsertWithPriceTickRangeWithNullTickSize) {
  EXPECT_CALL(*listings, add).Times(0);

  const auto [code, content] = controller->insert_listing(
      insert_body(R"([{"tickSize":null,"upperLimit":10}])"));

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_EQ(content, TickSizeRequired);
}

TEST_F(HttpListingControllerPriceTickRanges,
       ReportsMissingTickSizeBeforeSeveralRangesWithoutUpperLimitOnInsert) {
  EXPECT_CALL(*listings, add).Times(0);

  const auto [code, content] =
      controller->insert_listing(insert_body(R"([{"tickSize":0.01},{}])"));

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_EQ(content, TickSizeRequired);
}

TEST_F(HttpListingControllerPriceTickRanges,
       RejectsInsertWithSeveralPriceTickRangesWithoutUpperLimit) {
  EXPECT_CALL(*listings, add).Times(0);

  const auto [code, content] = controller->insert_listing(
      insert_body(R"([{"tickSize":0.01},{"tickSize":0.1}])"));

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_EQ(content, SeveralRangesWithoutUpperLimit);
}

TEST_F(HttpListingControllerPriceTickRanges,
       RejectsInsertWithNullUpperLimitNextToRangeWithoutUpperLimit) {
  EXPECT_CALL(*listings, add).Times(0);

  const auto [code, content] = controller->insert_listing(
      insert_body(R"([{"tickSize":0.01,"upperLimit":null},{"tickSize":0.1}])"));

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_EQ(content, SeveralRangesWithoutUpperLimit);
}

TEST_F(HttpListingControllerPriceTickRanges,
       InsertsListingWithSinglePriceTickRangeWithoutUpperLimit) {
  EXPECT_CALL(*listings,
              add(has_price_tick_ranges(ElementsAre(
                  is_price_tick_range_patch(0.01, Optional(DoubleEq(10.0))),
                  is_price_tick_range_patch(0.1, Eq(std::nullopt))))))
      .WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->insert_listing(
      insert_body(R"([{"tickSize":0.01,"upperLimit":10},{"tickSize":0.1}])"));

  EXPECT_EQ(code, Code::Created);
}

TEST_F(HttpListingControllerPriceTickRanges,
       ReportsAbsentListingBeforeMissingTickSizeOnUpdateOfSymbol) {
  EXPECT_CALL(*listings, select_single(Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::ResponseCardinalityError}));
  EXPECT_CALL(*listings, update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] = controller->update_listing(
      "AAPL", R"({"symbol":"MSFT","priceTickRanges":[{"upperLimit":10}]})");

  EXPECT_EQ(code, Code::Not_Found);
}

TEST_F(HttpListingControllerPriceTickRanges,
       RejectsUpdateWithPriceTickRangeWithoutTickSize) {
  EXPECT_CALL(*listings, update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] = controller->update_listing(
      "AAPL",
      update_body(R"([{"tickSize":0.01,"upperLimit":10},{"upperLimit":20}])"));

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_EQ(content, TickSizeRequired);
}

TEST_F(HttpListingControllerPriceTickRanges,
       ReportsMissingTickSizeBeforeSeveralRangesWithoutUpperLimitOnUpdate) {
  EXPECT_CALL(*listings, update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] = controller->update_listing(
      "AAPL", update_body(R"([{"tickSize":0.01},{}])"));

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_EQ(content, TickSizeRequired);
}

TEST_F(HttpListingControllerPriceTickRanges,
       RejectsUpdateWithSeveralPriceTickRangesWithoutUpperLimit) {
  EXPECT_CALL(*listings, update(_, Matcher<const std::string&>(_))).Times(0);

  const auto [code, content] = controller->update_listing(
      "AAPL", update_body(R"([{"tickSize":0.01},{"tickSize":0.1}])"));

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_EQ(content, SeveralRangesWithoutUpperLimit);
}

TEST_F(HttpListingControllerPriceTickRanges,
       UpdatesListingWithOnlyPriceTickRanges) {
  EXPECT_CALL(
      *listings,
      update(has_price_tick_ranges(ElementsAre(
                 is_price_tick_range_patch(0.01, Optional(DoubleEq(10.0))),
                 is_price_tick_range_patch(0.1, Eq(std::nullopt)))),
             Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_stored_listing()));

  const auto [code, content] = controller->update_listing(
      "AAPL",
      update_body(R"([{"tickSize":0.01,"upperLimit":10},{"tickSize":0.1}])"));

  EXPECT_EQ(code, Code::Ok);
}

struct HttpListingControllerWriteReply : public Test {
  using Code = Pistache::Http::Code;
  using Listing = data_layer::Listing;

  HttpListingControllerWriteReply() {
    auto accessor = std::make_unique<NiceMock<mock::ListingAccessor>>();
    listings = accessor.get();
    controller = std::make_unique<ListingController>(
        std::move(accessor),
        std::make_unique<NiceMock<mock::DatasourceAccessor>>(),
        std::make_shared<NiceMock<mock::VenueAccessor>>());
  }

  static auto make_unencodable_listing() -> Listing {
    return Listing::create(
        Listing::Patch{}.with_venue_id("LSE").with_engine_type(
            util::invalid_enum_value<Listing::EngineType>()),
        42);
  }

  NiceMock<mock::ListingAccessor>* listings = nullptr;
  std::unique_ptr<ListingController> controller;
};

TEST_F(HttpListingControllerWriteReply, ReportsDataIntegrityViolationOnInsert) {
  EXPECT_CALL(*listings, add)
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::DataIntegrityViolationError}));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching","symbol":"AAPL"})");

  EXPECT_EQ(code, Code::Bad_Request);
  EXPECT_EQ(
      content,
      R"({"result":"Requested operation violates data integrity constraints"})");
}

TEST_F(HttpListingControllerWriteReply,
       RepliesCreatedWithEmptyBodyIfInsertedListingCanNotBeEncoded) {
  EXPECT_CALL(*listings, add).WillOnce(Return(make_unencodable_listing()));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching","symbol":"AAPL"})");

  EXPECT_EQ(code, Code::Created);
  EXPECT_THAT(content, IsEmpty());
}

TEST_F(HttpListingControllerWriteReply,
       RepliesCreatedWithStoredListingOnInsert) {
  const auto stored = make_stored_listing();
  EXPECT_CALL(*listings, add).WillOnce(Return(stored));

  const auto [code, content] = controller->insert_listing(
      R"({"venueId":"LSE","engineType":"Matching","symbol":"AAPL"})");

  EXPECT_EQ(code, Code::Created);
  EXPECT_EQ(content, json::ListingMarshaller::marshall(stored));
}

TEST_F(HttpListingControllerWriteReply, ReportsListingNotFoundOnUpdate) {
  EXPECT_CALL(*listings, update(_, Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::ResponseCardinalityError}));

  const auto [code, content] =
      controller->update_listing("AAPL", R"({"engineType":"Matching"})");

  EXPECT_EQ(code, Code::Not_Found);
  EXPECT_EQ(content,
            R"({"result":"Can not resolve a single Listing by a given key"})");
}

TEST_F(HttpListingControllerWriteReply,
       RepliesOkWithEmptyBodyIfUpdatedListingCanNotBeEncoded) {
  EXPECT_CALL(*listings, update(_, Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(make_unencodable_listing()));

  const auto [code, content] =
      controller->update_listing("AAPL", R"({"engineType":"Matching"})");

  EXPECT_EQ(code, Code::Ok);
  EXPECT_THAT(content, IsEmpty());
}

TEST_F(HttpListingControllerWriteReply,
       RepliesOkWithAllFieldsOfStoredListingOnUpdateById) {
  const auto stored = make_stored_listing();
  EXPECT_CALL(*listings, update(_, Matcher<std::uint64_t>(Eq(42U))))
      .WillOnce(Return(stored));

  const auto [code, content] =
      controller->update_listing("42", R"({"engineType":"Matching"})");

  EXPECT_EQ(code, Code::Ok);
  EXPECT_EQ(content, json::ListingMarshaller::marshall(stored));
}

TEST_F(HttpListingControllerWriteReply,
       RepliesOkWithAllFieldsOfStoredListingOnUpdateBySymbol) {
  const auto stored = make_stored_listing();
  EXPECT_CALL(*listings, update(_, Matcher<const std::string&>(Eq("AAPL"))))
      .WillOnce(Return(stored));

  const auto [code, content] =
      controller->update_listing("AAPL", R"({"engineType":"Matching"})");

  EXPECT_EQ(code, Code::Ok);
  EXPECT_EQ(content, json::ListingMarshaller::marshall(stored));
}

struct HttpListingControllerVenueListings : public Test {
  using Code = Pistache::Http::Code;
  using Listing = data_layer::Listing;
  using VenueListingKey = data_bridge::VenueListingKey;

  HttpListingControllerVenueListings() {
    auto accessor = std::make_unique<NiceMock<mock::ListingAccessor>>();
    listings = accessor.get();
    controller = std::make_unique<ListingController>(
        std::move(accessor),
        std::make_unique<NiceMock<mock::DatasourceAccessor>>(),
        venues);

    ON_CALL(*venues, select_single(_))
        .WillByDefault(Return(data_layer::Venue::create(
            data_layer::Venue::Patch{}.with_venue_id(std::string{VenueId}))));

    const auto not_found =
        tl::unexpected{data_bridge::Failure::ResponseCardinalityError};
    ON_CALL(*listings, select_single(A<std::uint64_t>()))
        .WillByDefault(Return(not_found));
    ON_CALL(*listings, select_single(A<const std::string&>()))
        .WillByDefault(Return(not_found));
    ON_CALL(*listings, select_single(A<const VenueListingKey&>()))
        .WillByDefault(Return(not_found));
    ON_CALL(*listings, update(_, A<std::uint64_t>()))
        .WillByDefault(Return(not_found));
    ON_CALL(*listings, update(_, A<const std::string&>()))
        .WillByDefault(Return(not_found));
    ON_CALL(*listings, update(_, A<const VenueListingKey&>()))
        .WillByDefault(Return(not_found));
  }

  static auto venue_listing_key(std::string symbol) -> VenueListingKey {
    return VenueListingKey{.venue_id = std::string{VenueId},
                           .symbol = std::move(symbol)};
  }

  constexpr static std::string_view VenueId{"LSE"};
  constexpr static std::string_view VenueNotResolved{
      R"({"result":"Can not resolve a Venue by the given venueId"})"};
  constexpr static std::string_view ListingNotResolved{
      R"({"result":"Can not resolve a single Listing by a given key"})"};
  constexpr static std::string_view DatabaseConnectionFailed{
      R"({"result":"Database connection failed"})"};

  std::shared_ptr<NiceMock<mock::VenueAccessor>> venues =
      std::make_shared<NiceMock<mock::VenueAccessor>>();
  NiceMock<mock::ListingAccessor>* listings = nullptr;
  std::unique_ptr<ListingController> controller;
};

TEST_F(HttpListingControllerVenueListings,
       ReportsUnknownVenueOnSelectOfAllVenueListings) {
  EXPECT_CALL(*venues, select_single(Eq(VenueId)))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::ResponseCardinalityError}));
  EXPECT_CALL(*listings, select_all_of_venue).Times(0);

  const auto [code, content] =
      controller->select_all_venue_listings(std::string{VenueId});

  EXPECT_EQ(code, Code::Not_Found);
  EXPECT_EQ(content, VenueNotResolved);
}

TEST_F(HttpListingControllerVenueListings,
       ReportsVenueLookupFailureOnSelectOfAllVenueListings) {
  EXPECT_CALL(*venues, select_single(Eq(VenueId)))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::DatabaseConnectionError}));
  EXPECT_CALL(*listings, select_all_of_venue).Times(0);

  const auto [code, content] =
      controller->select_all_venue_listings(std::string{VenueId});

  EXPECT_EQ(code, Code::Internal_Server_Error);
  EXPECT_EQ(content, DatabaseConnectionFailed);
}

TEST_F(HttpListingControllerVenueListings,
       ReportsFailureToSelectAllListingsOfVenue) {
  EXPECT_CALL(*listings, select_all_of_venue(Eq(VenueId)))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::DatabaseConnectionError}));

  const auto [code, content] =
      controller->select_all_venue_listings(std::string{VenueId});

  EXPECT_EQ(code, Code::Internal_Server_Error);
  EXPECT_EQ(content, DatabaseConnectionFailed);
}

TEST_F(HttpListingControllerVenueListings, RepliesWithListingsOfVenue) {
  const std::vector<Listing> selected{make_stored_listing()};
  EXPECT_CALL(*listings, select_all_of_venue(Eq(VenueId)))
      .WillOnce(Return(selected));

  const auto [code, content] =
      controller->select_all_venue_listings(std::string{VenueId});

  EXPECT_EQ(code, Code::Ok);
  EXPECT_EQ(content, json::ListingMarshaller::marshall(selected));
}

TEST_F(HttpListingControllerVenueListings,
       RepliesWithEmptyListingsOfVenueWithoutListings) {
  EXPECT_CALL(*listings, select_all_of_venue(Eq(VenueId)))
      .WillOnce(Return(std::vector<Listing>{}));

  const auto [code, content] =
      controller->select_all_venue_listings(std::string{VenueId});

  EXPECT_EQ(code, Code::Ok);
  EXPECT_EQ(content, R"({"listings":[]})");
}

TEST_F(HttpListingControllerVenueListings,
       ReportsUnknownVenueOnSelectOfVenueListing) {
  EXPECT_CALL(*venues, select_single(Eq(VenueId)))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::ResponseCardinalityError}));
  EXPECT_CALL(*listings, select_single(A<const VenueListingKey&>())).Times(0);

  const auto [code, content] =
      controller->select_venue_listing(venue_listing_key("AAPL"));

  EXPECT_EQ(code, Code::Not_Found);
  EXPECT_EQ(content, VenueNotResolved);
}

TEST_F(HttpListingControllerVenueListings,
       ReportsVenueLookupFailureOnSelectOfVenueListing) {
  EXPECT_CALL(*venues, select_single(Eq(VenueId)))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::DatabaseConnectionError}));
  EXPECT_CALL(*listings, select_single(A<const VenueListingKey&>())).Times(0);

  const auto [code, content] =
      controller->select_venue_listing(venue_listing_key("AAPL"));

  EXPECT_EQ(code, Code::Internal_Server_Error);
  EXPECT_EQ(content, DatabaseConnectionFailed);
}

TEST_F(HttpListingControllerVenueListings, ReportsListingNotResolvedOnVenue) {
  EXPECT_CALL(*listings, select_single(venue_listing_key("AAPL")))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::ResponseCardinalityError}));

  const auto [code, content] =
      controller->select_venue_listing(venue_listing_key("AAPL"));

  EXPECT_EQ(code, Code::Not_Found);
  EXPECT_EQ(content, ListingNotResolved);
}

TEST_F(HttpListingControllerVenueListings,
       ReportsFailureToSelectListingOfVenue) {
  EXPECT_CALL(*listings, select_single(venue_listing_key("AAPL")))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::DatabaseConnectionError}));

  const auto [code, content] =
      controller->select_venue_listing(venue_listing_key("AAPL"));

  EXPECT_EQ(code, Code::Internal_Server_Error);
  EXPECT_EQ(content, DatabaseConnectionFailed);
}

TEST_F(HttpListingControllerVenueListings,
       RepliesWithListingSelectedByVenueAndSymbol) {
  const auto stored = make_stored_listing();
  EXPECT_CALL(*listings, select_single(venue_listing_key("AAPL")))
      .WillOnce(Return(stored));

  const auto [code, content] =
      controller->select_venue_listing(venue_listing_key("AAPL"));

  EXPECT_EQ(code, Code::Ok);
  EXPECT_EQ(content, json::ListingMarshaller::marshall(stored));
}

TEST_F(HttpListingControllerVenueListings,
       ReportsUnknownVenueOnUpdateOfVenueListing) {
  EXPECT_CALL(*venues, select_single(Eq(VenueId)))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::ResponseCardinalityError}));
  EXPECT_CALL(*listings, update(_, A<const VenueListingKey&>())).Times(0);

  const auto [code, content] = controller->update_venue_listing(
      venue_listing_key("AAPL"), R"({"enabled":false})");

  EXPECT_EQ(code, Code::Not_Found);
  EXPECT_EQ(content, VenueNotResolved);
}

TEST_F(HttpListingControllerVenueListings,
       ReportsUnknownVenueBeforeMalformedBodyOnUpdateOfVenueListing) {
  EXPECT_CALL(*venues, select_single(Eq(VenueId)))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::ResponseCardinalityError}));

  const auto [code, content] = controller->update_venue_listing(
      venue_listing_key("AAPL"), R"({"enabled":)");

  EXPECT_EQ(code, Code::Not_Found);
  EXPECT_EQ(content, VenueNotResolved);
}

TEST_F(HttpListingControllerVenueListings,
       ReportsVenueLookupFailureOnUpdateOfVenueListing) {
  EXPECT_CALL(*venues, select_single(Eq(VenueId)))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::DatabaseConnectionError}));
  EXPECT_CALL(*listings, update(_, A<const VenueListingKey&>())).Times(0);

  const auto [code, content] = controller->update_venue_listing(
      venue_listing_key("AAPL"), R"({"enabled":false})");

  EXPECT_EQ(code, Code::Internal_Server_Error);
  EXPECT_EQ(content, DatabaseConnectionFailed);
}

TEST_F(HttpListingControllerVenueListings,
       ReportsListingNotResolvedOnVenueForRandomPriceSourceChecks) {
  EXPECT_CALL(*listings, select_single(venue_listing_key("AAPL")))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::ResponseCardinalityError}));
  EXPECT_CALL(*listings, update(_, A<const VenueListingKey&>())).Times(0);

  const auto [code, content] = controller->update_venue_listing(
      venue_listing_key("AAPL"),
      R"({"randomPriceSources":[{"symbol":"MSFT"}]})");

  EXPECT_EQ(code, Code::Not_Found);
  EXPECT_EQ(content, ListingNotResolved);
}

TEST_F(HttpListingControllerVenueListings,
       ReportsListingNotResolvedOnUpdateOfVenueListing) {
  EXPECT_CALL(*listings, update(_, venue_listing_key("AAPL")))
      .WillOnce(Return(
          tl::unexpected{data_bridge::Failure::ResponseCardinalityError}));

  const auto [code, content] = controller->update_venue_listing(
      venue_listing_key("AAPL"), R"({"enabled":false})");

  EXPECT_EQ(code, Code::Not_Found);
  EXPECT_EQ(content, ListingNotResolved);
}

TEST_F(HttpListingControllerVenueListings,
       RepliesOkWithListingUpdatedByVenueAndSymbol) {
  const auto stored = make_stored_listing();
  EXPECT_CALL(*listings, update(_, venue_listing_key("AAPL")))
      .WillOnce(Return(stored));

  const auto [code, content] = controller->update_venue_listing(
      venue_listing_key("AAPL"), R"({"enabled":false})");

  EXPECT_EQ(code, Code::Ok);
  EXPECT_EQ(content, json::ListingMarshaller::marshall(stored));
}

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::http::test
