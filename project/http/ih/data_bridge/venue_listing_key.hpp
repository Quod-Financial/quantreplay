#ifndef SIMULATOR_HTTP_IH_DATA_BRIDGE_VENUE_LISTING_KEY_HPP_
#define SIMULATOR_HTTP_IH_DATA_BRIDGE_VENUE_LISTING_KEY_HPP_

#include <fmt/format.h>

#include <string>

namespace simulator::http::data_bridge {

struct VenueListingKey {
  auto operator==(const VenueListingKey&) const -> bool = default;

  std::string venue_id;
  std::string symbol;
};

}  // namespace simulator::http::data_bridge

template <>
struct fmt::formatter<simulator::http::data_bridge::VenueListingKey> {
  using formattable = simulator::http::data_bridge::VenueListingKey;

  constexpr static auto parse(auto& ctx) { return ctx.begin(); }

  auto format(const formattable& key, auto& ctx) const -> decltype(ctx.out()) {
    return fmt::format_to(ctx.out(),
                          // clang-format off
                          "{{ "
                            "\"VenueListingKey\": {{ "
                              "\"venue_id\": \"{}\", "
                              "\"symbol\": \"{}\" "
                            "}} "
                          "}}",
                          // clang-format on
                          key.venue_id,
                          key.symbol);
  }
};

#endif  // SIMULATOR_HTTP_IH_DATA_BRIDGE_VENUE_LISTING_KEY_HPP_
