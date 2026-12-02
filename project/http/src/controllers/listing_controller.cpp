#include "ih/controllers/listing_controller.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <tl/expected.hpp>
#include <unordered_set>
#include <utility>
#include <vector>

#include "core/tools/numeric.hpp"
#include "data_layer/api/models/datasource.hpp"
#include "data_layer/api/models/listing.hpp"
#include "data_layer/api/models/price_tick_range.hpp"
#include "ih/marshalling/json/detail/keys.hpp"
#include "ih/marshalling/json/listing.hpp"
#include "ih/utils/response_formatters.hpp"
#include "log/logging.hpp"

namespace simulator::http {

namespace {

[[nodiscard]]
auto unmarshall_request_body(std::string_view body,
                             data_layer::Listing::Patch& dest,
                             Pistache::Http::Code& code,
                             std::string& content) noexcept -> bool {
  try {
    json::ListingUnmarshaller::unmarshall(body, dest);
    return true;
  } catch (const std::runtime_error& ex) {
    code = Pistache::Http::Code::Bad_Request;
    content = format_result_response(fmt::format("Bad request: {}", ex.what()));
  } catch (...) {
    log::err("failed to unmarshall Listing model, unexpected error raised");

    code = Pistache::Http::Code::Internal_Server_Error;
    content = format_result_response("Failed to unmarshall request body");
  }

  return false;
}

struct RandomPriceSettings {
  std::unordered_set<std::uint64_t> datasource_ids;
  std::optional<std::string> venue_id;
  bool from_stored_sources = false;
};

template <typename Sources>
auto collect_datasource_ids(const Sources& sources,
                            std::unordered_set<std::uint64_t>& datasource_ids)
    -> void {
  for (const auto& source : sources) {
    if (const auto& datasource_id = source.datasource_id()) {
      datasource_ids.emplace(*datasource_id);
    }
  }
}

[[nodiscard]]
auto resolve_random_price_settings(
    const data_layer::Listing::Patch& patch,
    const std::optional<data_layer::Listing>& current) -> RandomPriceSettings {
  RandomPriceSettings settings;

  if (current.has_value()) {
    settings.venue_id = current->venue_id();
  }

  if (const auto& patched_sources = patch.random_price_sources()) {
    collect_datasource_ids(*patched_sources, settings.datasource_ids);
  } else if (patch.venue_id().has_value() && current.has_value() &&
             *patch.venue_id() != current->venue_id()) {
    // A venue move keeps the stored sources, which must follow the listing.
    collect_datasource_ids(current->random_price_sources(),
                           settings.datasource_ids);
    settings.from_stored_sources = true;
  }
  if (patch.venue_id().has_value()) {
    settings.venue_id = *patch.venue_id();
  }

  return settings;
}

}  // namespace

ListingController::ListingController(
    std::unique_ptr<data_bridge::ListingAccessor> data_accessor,
    std::unique_ptr<data_bridge::DatasourceAccessor> datasource_accessor,
    std::shared_ptr<data_bridge::VenueAccessor> venue_accessor) noexcept
    : data_accessor_{std::move(data_accessor)},
      datasource_accessor_{std::move(datasource_accessor)},
      venue_accessor_{std::move(venue_accessor)} {}

auto ListingController::select_listing(const std::string& key) const -> Result {
  return reply_with_selected_listing(select_listing_by(key));
}

auto ListingController::select_all_listings() const -> Result {
  return reply_with_selected_listings(data_accessor_->select_all());
}

auto ListingController::select_venue_listing(
    const data_bridge::VenueListingKey& key) const -> Result {
  if (auto validation = venue_exists(key.venue_id); !validation.has_value()) {
    return std::move(validation.error());
  }

  return reply_with_selected_listing(select_listing_by(key));
}

auto ListingController::select_all_venue_listings(
    const std::string& venue_id) const -> Result {
  if (auto validation = venue_exists(venue_id); !validation.has_value()) {
    return std::move(validation.error());
  }

  return reply_with_selected_listings(
      data_accessor_->select_all_of_venue(venue_id));
}

auto ListingController::insert_listing(const std::string& body) const
    -> Result {
  Pistache::Http::Code code{};
  std::string content{};

  data_layer::Listing::Patch listing_snapshot;
  if (!unmarshall_request_body(body, listing_snapshot, code, content)) {
    return std::make_pair(code, std::move(content));
  }

  if (auto validation = new_listing_has_engine_type(listing_snapshot);
      !validation.has_value()) {
    return std::move(validation.error());
  }

  if (auto validation =
          validate_random_price_source(listing_snapshot, std::nullopt);
      !validation.has_value()) {
    return std::move(validation.error());
  }

  if (auto validation = validate_price_tick_ranges(listing_snapshot);
      !validation.has_value()) {
    return std::move(validation.error());
  }

  auto result = data_accessor_->add(listing_snapshot);
  if (result) {
    log::info("successfully added a new listing");
    code = Pistache::Http::Code::Created;
    content = format_written_entity_response<json::ListingMarshaller>(*result);
  } else {
    const auto failure = result.error();
    content = format_error_response(failure);
    switch (failure) {
      case data_bridge::Failure::MalformedInput:
      case data_bridge::Failure::DataIntegrityViolationError:
        code = Pistache::Http::Code::Bad_Request;
        break;
      default:
        code = Pistache::Http::Code::Internal_Server_Error;
        break;
    }
  }

  return std::make_pair(code, std::move(content));
}

template <typename Key>
auto ListingController::update_listing_by(const Key& key,
                                          const std::string& body) const
    -> Result {
  Pistache::Http::Code code{};
  std::string content{};

  data_layer::Listing::Patch patch{};
  if (!unmarshall_request_body(body, patch, code, content)) {
    return std::make_pair(code, std::move(content));
  }

  if (patch.random_price_sources().has_value() || patch.symbol().has_value() ||
      patch.venue_id().has_value()) {
    auto current = select_listing_by(key);

    if (!current) {
      const auto failure = current.error();
      content = format_error_response(failure);
      code = failure == data_bridge::Failure::ResponseCardinalityError
                 ? Pistache::Http::Code::Not_Found
                 : Pistache::Http::Code::Internal_Server_Error;
      return std::make_pair(code, std::move(content));
    }

    if (auto validation = validate_random_price_source(
            patch, std::make_optional(std::move(current).value()));
        !validation.has_value()) {
      return std::move(validation.error());
    }
  }

  if (auto validation = validate_price_tick_ranges(patch);
      !validation.has_value()) {
    return std::move(validation.error());
  }

  auto result = write_listing_patch(std::move(patch), key);

  if (result) {
    code = Pistache::Http::Code::Ok;
    content = format_written_entity_response<json::ListingMarshaller>(*result);

    log::info("successfully updated the listing by `{}' key", key);
  } else {
    const auto failure = result.error();
    content = format_error_response(failure);
    switch (failure) {
      case data_bridge::Failure::MalformedInput:
      case data_bridge::Failure::DataIntegrityViolationError:
        code = Pistache::Http::Code::Bad_Request;
        break;
      case data_bridge::Failure::ResponseCardinalityError:
        code = Pistache::Http::Code::Not_Found;
        break;
      default:
        code = Pistache::Http::Code::Internal_Server_Error;
        break;
    }
  }

  return std::make_pair(code, std::move(content));
}

auto ListingController::update_listing(const std::string& key,
                                       const std::string& body) const
    -> Result {
  return update_listing_by(key, body);
}

auto ListingController::update_venue_listing(
    const data_bridge::VenueListingKey& key, const std::string& body) const
    -> Result {
  if (auto validation = venue_exists(key.venue_id); !validation.has_value()) {
    return std::move(validation.error());
  }

  return update_listing_by(key, body);
}

auto ListingController::select_listing_by(const std::string& key) const
    -> tl::expected<data_layer::Listing, data_bridge::Failure> {
  if (core::is_number(key)) {
    return data_accessor_->select_single(std::stoull(key));
  }
  return data_accessor_->select_single(key);
}

auto ListingController::select_listing_by(
    const data_bridge::VenueListingKey& key) const
    -> tl::expected<data_layer::Listing, data_bridge::Failure> {
  return data_accessor_->select_single(key);
}

auto ListingController::write_listing_patch(data_layer::Listing::Patch patch,
                                            const std::string& key) const
    -> tl::expected<data_layer::Listing, data_bridge::Failure> {
  if (core::is_number(key)) {
    return data_accessor_->update(std::move(patch), std::stoull(key));
  }
  return data_accessor_->update(std::move(patch), key);
}

auto ListingController::write_listing_patch(
    data_layer::Listing::Patch patch,
    const data_bridge::VenueListingKey& key) const
    -> tl::expected<data_layer::Listing, data_bridge::Failure> {
  return data_accessor_->update(std::move(patch), key);
}

auto ListingController::venue_exists(const std::string& venue_id) const
    -> Validation {
  const auto venue = venue_accessor_->select_single(venue_id);
  if (venue.has_value()) {
    return {};
  }

  if (venue.error() == data_bridge::Failure::ResponseCardinalityError) {
    return tl::make_unexpected(
        Result{Pistache::Http::Code::Not_Found,
               format_result_response(
                   "Can not resolve a Venue by the given venueId")});
  }

  return tl::make_unexpected(Result{Pistache::Http::Code::Internal_Server_Error,
                                    format_error_response(venue.error())});
}

auto ListingController::reply_with_selected_listing(
    const tl::expected<data_layer::Listing, data_bridge::Failure>& result)
    -> Result {
  Pistache::Http::Code code{};
  std::string content{};

  if (result) {
    const data_layer::Listing& selected = result.value();
    try {
      content = json::ListingMarshaller::marshall(selected);
      code = Pistache::Http::Code::Ok;
    } catch (const std::exception& ex) {
      log::warn("failed to marshall listing model to JSON: {}", ex.what());
      code = Pistache::Http::Code::Internal_Server_Error;
      content = format_result_response("failed to marshall Listing model");
    }
  } else {
    const auto failure = result.error();
    content = format_error_response(failure);
    switch (failure) {
      case data_bridge::Failure::ResponseCardinalityError:
        code = Pistache::Http::Code::Not_Found;
        break;
      default:
        code = Pistache::Http::Code::Internal_Server_Error;
        break;
    }
  }

  return std::make_pair(code, std::move(content));
}

auto ListingController::reply_with_selected_listings(
    const tl::expected<std::vector<data_layer::Listing>, data_bridge::Failure>&
        result) -> Result {
  Pistache::Http::Code code{};
  std::string content{};

  if (result) {
    try {
      const std::vector<data_layer::Listing>& selected = result.value();
      content = json::ListingMarshaller::marshall(selected);
      code = Pistache::Http::Code::Ok;
      log::info("selected {} listing records", selected.size());
    } catch (const std::exception& ex) {
      log::warn("failed to marshall listings list to JSON: {}", ex.what());
      code = Pistache::Http::Code::Internal_Server_Error;
      content = format_result_response("failed to marshall listings list");
    }
  } else {
    const auto failure = result.error();
    content = format_error_response(failure);
    code = Pistache::Http::Code::Internal_Server_Error;
  }

  return std::make_pair(code, std::move(content));
}

auto ListingController::new_listing_has_engine_type(
    const data_layer::Listing::Patch& patch) -> Validation {
  if (patch.engine_type().value().has_value()) {
    return {};
  }

  return tl::make_unexpected(Result{
      Pistache::Http::Code::Bad_Request,
      format_result_response(fmt::format("{} is required for a new listing",
                                         json::listing_key::EngineType))});
}

auto ListingController::validate_random_price_source(
    const data_layer::Listing::Patch& patch,
    const std::optional<data_layer::Listing>& current) const -> Validation {
  if (auto validation = validate_random_price_symbols(patch, current);
      !validation.has_value()) {
    return validation;
  }

  const auto settings = resolve_random_price_settings(patch, current);
  return validate_random_price_datasources(
      settings.datasource_ids,
      settings.venue_id,
      settings.from_stored_sources ? SourcesOrigin::StoredListing
                                   : SourcesOrigin::Request);
}

auto ListingController::listing_updated_symbol_does_not_reference_itself(
    const data_layer::Listing::Patch& patch,
    const std::optional<data_layer::Listing>& current) -> Validation {
  if (!patch.symbol().has_value() || !current.has_value()) {
    return {};
  }

  for (const auto& stored : current->random_price_sources()) {
    if (!stored.datasource_id().has_value() &&
        stored.symbol() == *patch.symbol()) {
      return tl::make_unexpected(
          Result{Pistache::Http::Code::Bad_Request,
                 format_result_response(fmt::format(
                     "the listing can not take the `{}' symbol, which a local "
                     "venue random price source of the listing refers to",
                     *patch.symbol()))});
    }
  }
  return {};
}

auto ListingController::listing_does_not_reference_itself(
    const std::vector<data_layer::ListingRandomPriceSource::Patch>&
        random_price_sources,
    const std::optional<std::string>& listing_symbol) -> Validation {
  for (const auto& patched : random_price_sources) {
    if (patched.symbol().empty()) {
      return tl::make_unexpected(
          Result{Pistache::Http::Code::Bad_Request,
                 format_result_response(fmt::format(
                     "{} of a random price source must not be empty",
                     json::listing_random_price_source_key::Symbol))});
    }

    if (!patched.datasource_id().has_value() &&
        listing_symbol == patched.symbol()) {
      return tl::make_unexpected(
          Result{Pistache::Http::Code::Bad_Request,
                 format_result_response(fmt::format(
                     "{} `{}' of a local venue random price source must not "
                     "refer to the listing itself",
                     json::listing_random_price_source_key::Symbol,
                     patched.symbol()))});
    }
  }

  return {};
}

auto ListingController::validate_random_price_symbols(
    const data_layer::Listing::Patch& patch,
    const std::optional<data_layer::Listing>& current) -> Validation {
  if (!patch.random_price_sources().has_value()) {
    return listing_updated_symbol_does_not_reference_itself(patch, current);
  }

  std::optional<std::string> listing_symbol = patch.symbol();
  if (!listing_symbol.has_value() && current.has_value()) {
    listing_symbol = current->symbol();
  }
  return listing_does_not_reference_itself(*patch.random_price_sources(),
                                           listing_symbol);
}

auto ListingController::validate_random_price_datasources(
    const std::unordered_set<std::uint64_t>& datasource_ids,
    const std::optional<std::string>& venue_id,
    SourcesOrigin origin) const -> Validation {
  for (const std::uint64_t datasource_id : datasource_ids) {
    auto validation =
        select_random_price_datasource(datasource_id)
            .and_then([&venue_id,
                       origin](const data_layer::Datasource& datasource) {
              return validate_datasource_venue(datasource, venue_id, origin);
            });
    if (!validation.has_value()) {
      return validation;
    }
  }

  return {};
}

auto ListingController::select_random_price_datasource(
    std::uint64_t datasource_id) const
    -> tl::expected<data_layer::Datasource, Result> {
  auto datasource = datasource_accessor_->select_single(datasource_id);
  if (datasource.has_value()) {
    return std::move(*datasource);
  }

  const auto& failure = datasource.error();
  if (failure.failure == data_bridge::Failure::ResponseCardinalityError) {
    return tl::make_unexpected(
        Result{Pistache::Http::Code::Bad_Request,
               format_result_response(fmt::format(
                   "{} `{}' does not refer to an existing datasource",
                   json::listing_random_price_source_key::DatasourceId,
                   datasource_id))});
  }

  log::warn("failed to select the `{}' data source referenced by {}: {}",
            datasource_id,
            json::listing_random_price_source_key::DatasourceId,
            failure.message);
  return tl::make_unexpected(
      Result{Pistache::Http::Code::Internal_Server_Error,
             format_result_response(fmt::format(
                 "Failed to select the datasource referenced by {}",
                 json::listing_random_price_source_key::DatasourceId))});
}

auto ListingController::validate_datasource_venue(
    const data_layer::Datasource& datasource,
    const std::optional<std::string>& venue_id,
    SourcesOrigin origin) -> Validation {
  if (!venue_id.has_value() || datasource.venue_id() == *venue_id) {
    return {};
  }

  if (origin == SourcesOrigin::StoredListing) {
    return tl::make_unexpected(
        Result{Pistache::Http::Code::Bad_Request,
               format_result_response(fmt::format(
                   "the listing can not move to the `{}' venue while its "
                   "random price source refers to the datasource `{}' of "
                   "another venue",
                   *venue_id,
                   datasource.datasource_id()))});
  }

  return tl::make_unexpected(
      Result{Pistache::Http::Code::Bad_Request,
             format_result_response(fmt::format(
                 "{} `{}' must refer to a datasource on the `{}' venue",
                 json::listing_random_price_source_key::DatasourceId,
                 datasource.datasource_id(),
                 *venue_id))});
}

auto ListingController::validate_price_tick_ranges(
    const data_layer::Listing::Patch& patch) -> Validation {
  const auto& price_tick_ranges = patch.price_tick_ranges();
  if (!price_tick_ranges.has_value()) {
    return {};
  }

  if (auto validation =
          every_price_tick_range_has_tick_size(*price_tick_ranges);
      !validation.has_value()) {
    return validation;
  }

  return at_most_one_price_tick_range_has_no_upper_limit(*price_tick_ranges);
}

auto ListingController::every_price_tick_range_has_tick_size(
    const std::vector<data_layer::PriceTickRange::Patch>& price_tick_ranges)
    -> Validation {
  const bool every_range_has_tick_size = std::ranges::all_of(
      price_tick_ranges, [](const data_layer::PriceTickRange::Patch& range) {
        return range.tick_size().has_value();
      });
  if (every_range_has_tick_size) {
    return {};
  }

  return tl::make_unexpected(Result{
      Pistache::Http::Code::Bad_Request,
      format_result_response(fmt::format("{} is required for an entry of {}",
                                         json::price_tick_range_key::TickSize,
                                         json::listing_key::PriceTickRanges))});
}

auto ListingController::at_most_one_price_tick_range_has_no_upper_limit(
    const std::vector<data_layer::PriceTickRange::Patch>& price_tick_ranges)
    -> Validation {
  const auto ranges_without_upper_limit = std::ranges::count_if(
      price_tick_ranges, [](const data_layer::PriceTickRange::Patch& range) {
        return !range.upper_limit().has_value();
      });
  if (ranges_without_upper_limit <= 1) {
    return {};
  }

  return tl::make_unexpected(
      Result{Pistache::Http::Code::Bad_Request,
             format_result_response(fmt::format(
                 "{} must not contain more than one entry without {}",
                 json::listing_key::PriceTickRanges,
                 json::price_tick_range_key::UpperLimit))});
}

auto ListingController::format_error_response(data_bridge::Failure failure)
    -> std::string {
  std::string message;
  switch (failure) {
    case data_bridge::Failure::MalformedInput:
      message = "Required fields missing for Listing model in request";
      break;
    case data_bridge::Failure::DatabaseConnectionError:
      message = "Database connection failed";
      break;
    case data_bridge::Failure::ResponseDecodingError:
      message = "Failed to decode a database response";
      break;
    case data_bridge::Failure::ResponseCardinalityError:
      message = "Can not resolve a single Listing by a given key";
      break;
    case data_bridge::Failure::DataIntegrityViolationError:
      message = "Requested operation violates data integrity constraints";
      break;
    case data_bridge::Failure::UnknownError:
      message = "Unknown server error occurred";
      break;
  }
  return format_result_response(message);
}

}  // namespace simulator::http
