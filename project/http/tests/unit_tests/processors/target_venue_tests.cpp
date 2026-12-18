#include <gmock/gmock.h>
#include <pistache/http_defs.h>

#include <optional>
#include <string_view>

#include "ih/current_venue.hpp"
#include "ih/processors/target_venue.hpp"
#include "ih/utils/response_formatters.hpp"
#include "test_utils/processors.hpp"

namespace simulator::http::test {
namespace {

using namespace ::testing;  // NOLINT

constexpr std::string_view RequestedAction{"requested action"};

[[nodiscard]]
auto is_local(const CurrentVenue& venue) -> Matcher<const TargetVenue&> {
  return VariantWith<LocalVenue>(ResultOf(
      [](const LocalVenue& local) -> const CurrentVenue& {
        return local.venue.get();
      },
      Ref(venue)));
}

struct HttpTargetVenueResolutionOfVenueInstance : public Test {
  const std::optional<CurrentVenue> current_venue =
      util::make_current_venue("current_venue");
};

TEST_F(HttpTargetVenueResolutionOfVenueInstance,
       ResolvesRequestWithoutVenueToCurrentVenue) {
  ASSERT_THAT(resolve_target_venue("", current_venue, RequestedAction),
              is_local(current_venue.value()));
}

TEST_F(HttpTargetVenueResolutionOfVenueInstance,
       ResolvesRequestWithCurrentVenueIdToCurrentVenue) {
  ASSERT_THAT(
      resolve_target_venue("current_venue", current_venue, RequestedAction),
      is_local(current_venue.value()));
}

TEST_F(HttpTargetVenueResolutionOfVenueInstance,
       ResolvesRequestWithOtherVenueIdToForeignVenue) {
  ASSERT_THAT(
      resolve_target_venue("other_venue", current_venue, RequestedAction),
      VariantWith<ForeignVenue>(Field(&ForeignVenue::id, Eq("other_venue"))));
}

TEST(HttpTargetVenueResolutionOfAdminOnlyInstance,
     RequiresVenueInRequestWithoutVenue) {
  ASSERT_THAT(
      resolve_target_venue("", std::nullopt, RequestedAction),
      VariantWith<VenueRequired>(AllOf(
          Field(&VenueRequired::code, Eq(Pistache::Http::Code::Not_Found)),
          Field(&VenueRequired::body, Eq(format_venue_required_response())))));
}

TEST(HttpTargetVenueResolutionOfAdminOnlyInstance,
     ResolvesRequestWithVenueIdToForeignVenue) {
  ASSERT_THAT(
      resolve_target_venue("other_venue", std::nullopt, RequestedAction),
      VariantWith<ForeignVenue>(Field(&ForeignVenue::id, Eq("other_venue"))));
}

}  // namespace
}  // namespace simulator::http::test
