#include "ih/ladders/ladder_validator.hpp"

#include <cstdint>
#include <gsl/pointers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "common/attributes.hpp"
#include "common/checker_utils.hpp"
#include "common/validation.hpp"
#include "core/tools/price_tick_ranges.hpp"
#include "protocol/admin/ladder.hpp"

namespace simulator::trading_system::quoting_engine {
namespace {

enum class Rule : std::uint8_t {
  QuantityMinimum,
  QuantityMaximum,
  QuantityMultiple,
  PriceTick
};

using EntryValidation = Validation<protocol::LadderLevel, Rule>;

[[nodiscard]]
constexpr auto describe_bid_violation(Rule rule) -> std::string_view {
  switch (rule) {
    case Rule::QuantityMinimum:
      return "minimal bid quantity constraint violated";
    case Rule::QuantityMaximum:
      return "maximal bid quantity constraint violated";
    case Rule::QuantityMultiple:
      return "bid quantity multiple constraint violated";
    case Rule::PriceTick:
      return "bid price tick constraint violated";
  }
  return "bid violates an unknown quote rule";
}

[[nodiscard]]
constexpr auto describe_ask_violation(Rule rule) -> std::string_view {
  switch (rule) {
    case Rule::QuantityMinimum:
      return "minimal ask quantity constraint violated";
    case Rule::QuantityMaximum:
      return "maximal ask quantity constraint violated";
    case Rule::QuantityMultiple:
      return "ask quantity multiple constraint violated";
    case Rule::PriceTick:
      return "ask price tick constraint violated";
  }
  return "ask violates an unknown quote rule";
}

class QuantityRespectsMinimum {
 public:
  explicit QuantityRespectsMinimum(std::optional<MinQuantity> minimum)
      : minimum_{minimum} {}

  auto operator()(const protocol::LadderLevel& entry) const
      -> std::optional<Rule> {
    return field_respects_minimum(
        entry.quantity, minimum_, Rule::QuantityMinimum);
  }

 private:
  std::optional<MinQuantity> minimum_;
};

class QuantityRespectsMaximum {
 public:
  explicit QuantityRespectsMaximum(std::optional<MaxQuantity> maximum)
      : maximum_{maximum} {}

  auto operator()(const protocol::LadderLevel& entry) const
      -> std::optional<Rule> {
    return field_respects_maximum(
        entry.quantity, maximum_, Rule::QuantityMaximum);
  }

 private:
  std::optional<MaxQuantity> maximum_;
};

class QuantityRespectsTick {
 public:
  explicit QuantityRespectsTick(std::optional<QuantityTick> tick)
      : tick_{tick} {}

  auto operator()(const protocol::LadderLevel& entry) const
      -> std::optional<Rule> {
    return field_respects_tick(entry.quantity, tick_, Rule::QuantityMultiple);
  }

 private:
  std::optional<QuantityTick> tick_;
};

class PriceRespectsTick {
 public:
  explicit PriceRespectsTick(const core::PriceTickRanges& tick_ranges)
      : tick_ranges_{&tick_ranges} {}

  auto operator()(const protocol::LadderLevel& entry) const
      -> std::optional<Rule> {
    return price_respects_tick(entry.price, *tick_ranges_, Rule::PriceTick);
  }

 private:
  gsl::not_null<const core::PriceTickRanges*> tick_ranges_;
};

}  // namespace

LadderValidator::LadderValidator(const Instrument& instrument)
    : price_tick_ranges_{instrument.price_tick_ranges},
      quantity_tick_{instrument.quantity_tick},
      min_quantity_{instrument.min_quantity},
      max_quantity_{instrument.max_quantity} {}

auto LadderValidator::find_violation(
    const protocol::LadderPublicationRequest& request) const
    -> std::optional<std::string> {
  if (request.bids.empty() && request.asks.empty()) {
    return std::make_optional<std::string>("quote has neither bids nor asks");
  }

  if (auto violation = find_violation(request.bids, LadderSide::Bid)) {
    return violation;
  }
  return find_violation(request.asks, LadderSide::Ask);
}

auto LadderValidator::find_violation(
    const std::vector<protocol::LadderLevel>& entries, LadderSide side) const
    -> std::optional<std::string> {
  const EntryValidation::ErrorDescriber describe =
      side == LadderSide::Bid ? describe_bid_violation : describe_ask_violation;

  for (const auto& entry : entries) {
    EntryValidation validation{entry, describe};
    validation.expect(QuantityRespectsMinimum{min_quantity_})
        .expect(QuantityRespectsMaximum{max_quantity_})
        .expect(QuantityRespectsTick{quantity_tick_})
        .expect(PriceRespectsTick{price_tick_ranges_});

    if (!validation.successful()) {
      return std::make_optional<std::string>(validation.error_description());
    }
  }
  return std::nullopt;
}

}  // namespace simulator::trading_system::quoting_engine
