#include <gmock/gmock.h>

#include <optional>
#include <utility>
#include <vector>

#include "common/attributes.hpp"
#include "common/instrument.hpp"
#include "core/domain/attributes.hpp"
#include "core/tools/price_tick_ranges.hpp"
#include "ih/ladders/ladder_validator.hpp"
#include "protocol/admin/ladder.hpp"

namespace simulator::trading_system::quoting_engine::test {
namespace {

using namespace ::testing;  // NOLINT

// NOLINTBEGIN(*magic-numbers*)

struct QuotingEngineLadderValidator : public Test {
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
  static auto make_constrained_instrument() -> Instrument {
    Instrument instrument;
    instrument.price_tick_ranges = core::PriceTickRanges{{.tick_size = 0.25}};
    instrument.quantity_tick = QuantityTick{10};
    instrument.min_quantity = MinQuantity{20};
    instrument.max_quantity = MaxQuantity{1000};
    return instrument;
  }

  LadderValidator validator{make_constrained_instrument()};
};

TEST_F(QuotingEngineLadderValidator, RefusesLadderWithoutEntries) {
  ASSERT_THAT(validator.find_violation(make_request({}, {})),
              Optional(Eq("quote has neither bids nor asks")));
}

TEST_F(QuotingEngineLadderValidator, RefusesEntryWithZeroQuantity) {
  const LadderValidator unconstrained_validator{Instrument{}};
  const auto request = make_request({}, {make_entry(1.25, 0)});

  ASSERT_THAT(unconstrained_validator.find_violation(request),
              Optional(Eq("minimal ask quantity constraint violated")));
}

TEST_F(QuotingEngineLadderValidator, RefusesQuantityBelowListingMinimum) {
  const auto request = make_request({}, {make_entry(1.25, 10)});

  ASSERT_THAT(validator.find_violation(request),
              Optional(Eq("minimal ask quantity constraint violated")));
}

TEST_F(QuotingEngineLadderValidator, RefusesQuantityAboveListingMaximum) {
  const auto request = make_request({make_entry(1.25, 1010)}, {});

  ASSERT_THAT(validator.find_violation(request),
              Optional(Eq("maximal bid quantity constraint violated")));
}

TEST_F(QuotingEngineLadderValidator, RefusesQuantityNotMultipleOfListingTick) {
  const auto request = make_request({make_entry(1.25, 25)}, {});

  ASSERT_THAT(validator.find_violation(request),
              Optional(Eq("bid quantity multiple constraint violated")));
}

TEST_F(QuotingEngineLadderValidator, RefusesPriceNotMultipleOfListingTick) {
  const auto request = make_request({}, {make_entry(1.3, 100)});

  ASSERT_THAT(validator.find_violation(request),
              Optional(Eq("ask price tick constraint violated")));
}

TEST_F(QuotingEngineLadderValidator, RefusesLadderWithAnyViolatingEntry) {
  const auto request = make_request(
      {make_entry(1.25, 100)}, {make_entry(1.5, 100), make_entry(1.75, 25)});

  ASSERT_THAT(validator.find_violation(request),
              Optional(Eq("ask quantity multiple constraint violated")));
}

TEST_F(QuotingEngineLadderValidator,
       AcceptsLadderRespectingListingConstraints) {
  const auto request = make_request({make_entry(1.25, 20), make_entry(1, 1000)},
                                    {make_entry(1.5, 100)});

  ASSERT_EQ(validator.find_violation(request), std::nullopt);
}

TEST_F(QuotingEngineLadderValidator, AcceptsBidOnlyLadder) {
  const auto request = make_request({make_entry(1.25, 100)}, {});

  ASSERT_EQ(validator.find_violation(request), std::nullopt);
}

TEST_F(QuotingEngineLadderValidator, AcceptsAskOnlyLadder) {
  const auto request = make_request({}, {make_entry(1.5, 100)});

  ASSERT_EQ(validator.find_violation(request), std::nullopt);
}

TEST_F(QuotingEngineLadderValidator, AcceptsCrossedLadder) {
  const auto request =
      make_request({make_entry(1.75, 100)}, {make_entry(1.5, 100)});

  ASSERT_EQ(validator.find_violation(request), std::nullopt);
}

TEST_F(QuotingEngineLadderValidator, AcceptsLockedLadder) {
  const auto request =
      make_request({make_entry(1.5, 100)}, {make_entry(1.5, 100)});

  ASSERT_EQ(validator.find_violation(request), std::nullopt);
}

struct QuotingEngineLadderValidatorWithTickRanges
    : public QuotingEngineLadderValidator {
  [[nodiscard]]
  static auto make_instrument_with_tick_ranges() -> Instrument {
    Instrument instrument;
    instrument.price_tick_ranges = core::PriceTickRanges{
        {.tick_size = 0.25, .upper_limit = 10.0}, {.tick_size = 0.3}};
    return instrument;
  }

  LadderValidator ranges_validator{make_instrument_with_tick_ranges()};
};

TEST_F(QuotingEngineLadderValidatorWithTickRanges,
       RefusesBidPriceMultipleOnlyOfTickOfAnotherRange) {
  const auto request = make_request({make_entry(9.6, 100)}, {});

  ASSERT_THAT(ranges_validator.find_violation(request),
              Optional(Eq("bid price tick constraint violated")));
}

TEST_F(QuotingEngineLadderValidatorWithTickRanges,
       RefusesAskPriceMultipleOnlyOfTickOfAnotherRange) {
  const auto request = make_request({}, {make_entry(10.25, 100)});

  ASSERT_THAT(ranges_validator.find_violation(request),
              Optional(Eq("ask price tick constraint violated")));
}

TEST_F(QuotingEngineLadderValidatorWithTickRanges,
       AcceptsEachPriceMultipleOfTickOfItsRange) {
  const auto request =
      make_request({make_entry(9.75, 100)}, {make_entry(10.2, 100)});

  ASSERT_EQ(ranges_validator.find_violation(request), std::nullopt);
}

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::trading_system::quoting_engine::test
