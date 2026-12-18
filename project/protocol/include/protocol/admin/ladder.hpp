#ifndef SIMULATOR_PROTOCOL_ADMIN_LADDER_HPP_
#define SIMULATOR_PROTOCOL_ADMIN_LADDER_HPP_

#include <fmt/format.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/domain/attributes.hpp"
#include "core/domain/instrument_descriptor.hpp"

namespace simulator::protocol {

struct LadderLevel {
  Price price;
  Quantity quantity;

  [[nodiscard]]
  auto operator==(const LadderLevel&) const -> bool = default;
};

struct LadderPublicationRequest {
  InstrumentDescriptor instrument;
  std::vector<LadderLevel> bids;
  std::vector<LadderLevel> asks;
};

struct LadderPublicationReply {
  enum class Result : std::uint8_t {
    Published,
    ListingNotFound,
    AmbiguousListing,
    InvalidRequest
  };

  std::optional<Result> result;
  std::optional<LadderId> ladder_id;
  std::string error_message;
};

struct LadderCancellationRequest {
  LadderId ladder_id;
};

struct LadderCancellationReply {
  enum class Result : std::uint8_t { Cancelled, LadderNotFound };

  std::optional<Result> result;
};

}  // namespace simulator::protocol

template <>
struct fmt::formatter<simulator::protocol::LadderLevel> {
  using formattable = simulator::protocol::LadderLevel;

  constexpr static auto parse(format_parse_context& ctx) { return ctx.begin(); }

  static auto format(const formattable& entry, format_context& context)
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::LadderPublicationRequest> {
  using formattable = simulator::protocol::LadderPublicationRequest;

  constexpr static auto parse(format_parse_context& ctx) { return ctx.begin(); }

  static auto format(const formattable& request, format_context& context)
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::LadderPublicationReply::Result>
    : public formatter<std::string_view> {
  using formattable = simulator::protocol::LadderPublicationReply::Result;

  auto format(formattable result, format_context& context) const
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::LadderPublicationReply> {
  using formattable = simulator::protocol::LadderPublicationReply;

  constexpr static auto parse(format_parse_context& ctx) { return ctx.begin(); }

  static auto format(const formattable& reply, format_context& context)
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::LadderCancellationRequest> {
  using formattable = simulator::protocol::LadderCancellationRequest;

  constexpr static auto parse(format_parse_context& ctx) { return ctx.begin(); }

  static auto format(const formattable& request, format_context& context)
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::LadderCancellationReply::Result>
    : public formatter<std::string_view> {
  using formattable = simulator::protocol::LadderCancellationReply::Result;

  auto format(formattable result, format_context& context) const
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::LadderCancellationReply> {
  using formattable = simulator::protocol::LadderCancellationReply;

  constexpr static auto parse(format_parse_context& ctx) { return ctx.begin(); }

  static auto format(const formattable& reply, format_context& context)
      -> decltype(context.out());
};

#endif  // SIMULATOR_PROTOCOL_ADMIN_LADDER_HPP_
