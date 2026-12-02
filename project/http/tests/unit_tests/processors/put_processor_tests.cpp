#include <gmock/gmock.h>

#include <cstdint>
#include <memory>
#include <string>
#include <tl/expected.hpp>
#include <utility>

#include "data_layer/api/models/venue.hpp"
#include "ih/controllers/listing_controller.hpp"
#include "ih/data_bridge/operation_failure.hpp"
#include "ih/data_bridge/venue_listing_key.hpp"
#include "ih/processors/put_processor.hpp"
#include "ih/router.hpp"
#include "mocks/datasource_accessor.hpp"
#include "mocks/delete_processor.hpp"
#include "mocks/get_processor.hpp"
#include "mocks/head_processor.hpp"
#include "mocks/listing_accessor.hpp"
#include "mocks/post_processor.hpp"
#include "mocks/venue_accessor.hpp"
#include "test_utils/processors.hpp"

namespace simulator::http::test {
namespace {

using namespace ::testing;  // NOLINT

struct HttpPutProcessorUpdateVenueListing : public Test {
  using VenueListingKey = data_bridge::VenueListingKey;

  HttpPutProcessorUpdateVenueListing() {
    ON_CALL(*venues, select_single(_))
        .WillByDefault(Return(data_layer::Venue::create(
            data_layer::Venue::Patch{}.with_venue_id("other_venue"))));

    const auto not_found =
        tl::unexpected{data_bridge::Failure::ResponseCardinalityError};
    ON_CALL(*listings, update(_, A<std::uint64_t>()))
        .WillByDefault(Return(not_found));
    ON_CALL(*listings, update(_, A<const std::string&>()))
        .WillByDefault(Return(not_found));
    ON_CALL(*listings, update(_, A<const VenueListingKey&>()))
        .WillByDefault(Return(not_found));
  }

  auto put_request(const std::string& target) const -> void {
    const auto request =
        util::make_request("PUT", target, {}, R"({"enabled":false})");
    auto response_writer = util::make_response_writer(*router);
    router->onRequest(request, std::move(response_writer.writer));
  }

  std::shared_ptr<NiceMock<http::mock::VenueAccessor>> venues =
      std::make_shared<NiceMock<http::mock::VenueAccessor>>();
  std::unique_ptr<NiceMock<http::mock::ListingAccessor>> owned_listings =
      std::make_unique<NiceMock<http::mock::ListingAccessor>>();
  NiceMock<http::mock::ListingAccessor>* listings = owned_listings.get();
  std::unique_ptr<Router> router = std::make_unique<Router>(
      std::make_shared<mock::GetProcessor>(),
      std::make_shared<mock::HeadProcessor>(),
      std::make_shared<mock::PostProcessor>(),
      std::make_shared<PutProcessorImpl>(
          nullptr,
          std::make_shared<ListingController>(
              std::move(owned_listings),
              std::make_unique<NiceMock<http::mock::DatasourceAccessor>>(),
              venues),
          nullptr,
          nullptr,
          nullptr,
          nullptr),
      std::make_shared<mock::DeleteProcessor>());
};

TEST_F(HttpPutProcessorUpdateVenueListing, UpdatesListingOfUrlDecodedVenue) {
  EXPECT_CALL(*listings,
              update(_,
                     Matcher<const VenueListingKey&>(Field(
                         &VenueListingKey::venue_id, Eq("other_venue")))));

  put_request("/api/venues/other%5Fvenue/listings/AAPL");
}

TEST_F(HttpPutProcessorUpdateVenueListing, UpdatesListingByUrlDecodedSymbol) {
  EXPECT_CALL(*listings,
              update(_,
                     Matcher<const VenueListingKey&>(
                         Field(&VenueListingKey::symbol, Eq("EUR/USD")))));

  put_request("/api/venues/LSE/listings/EUR%2FUSD");
}

}  // namespace
}  // namespace simulator::http::test
