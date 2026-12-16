#ifndef SIMULATOR_PROTOCOL_ADMIN_TRADING_PHASE_HPP_
#define SIMULATOR_PROTOCOL_ADMIN_TRADING_PHASE_HPP_

#include <fmt/format.h>

#include <chrono>
#include <cstdint>
#include <optional>

namespace simulator::protocol {

struct HaltPhaseRequest {
  bool allow_cancels = false;
};

struct HaltPhaseReply {
  enum class Result : std::uint8_t {
    Halted,
    AlreadyHaltedByRequest,
    NoActivePhase,
    UnableToHalt,
    AuctionInProgress
  };

  std::optional<Result> result;
};

struct ResumePhaseRequest {
  struct Auction {
    // Venue-local time of day since midnight.
    std::chrono::seconds end_time;
    std::chrono::minutes end_time_range{0};

    auto operator==(const Auction& other) const -> bool = default;
  };

  std::optional<Auction> auction;

  auto operator==(const ResumePhaseRequest& other) const -> bool = default;
};

struct ResumePhaseReply {
  enum class Result : std::uint8_t {
    Resumed,
    NoRequestedHalt,
    AuctionInProgress,
    AuctionNotAllowedFromTradeAtLast,
    AuctionEndTimeNotInFuture
  };

  std::optional<Result> result;
};

}  // namespace simulator::protocol

template <>
struct fmt::formatter<simulator::protocol::HaltPhaseRequest> {
  using formattable = simulator::protocol::HaltPhaseRequest;

  constexpr auto parse(format_parse_context& ctx) { return ctx.begin(); }

  auto format(formattable request, format_context& context) const
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::HaltPhaseReply::Result>
    : public formatter<std::string_view> {
  using formattable = simulator::protocol::HaltPhaseReply::Result;

  auto format(formattable result, format_context& context) const
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::HaltPhaseReply> {
  using formattable = simulator::protocol::HaltPhaseReply;

  constexpr auto parse(format_parse_context& ctx) { return ctx.begin(); }

  auto format(formattable reply, format_context& context) const
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::ResumePhaseRequest::Auction> {
  using formattable = simulator::protocol::ResumePhaseRequest::Auction;

  constexpr static auto parse(format_parse_context& ctx) { return ctx.begin(); }

  static auto format(const formattable& auction, format_context& context)
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::ResumePhaseRequest> {
  using formattable = simulator::protocol::ResumePhaseRequest;

  constexpr auto parse(format_parse_context& ctx) { return ctx.begin(); }

  auto format(const formattable& request, format_context& context) const
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::ResumePhaseReply::Result>
    : public formatter<std::string_view> {
  using formattable = simulator::protocol::ResumePhaseReply::Result;

  auto format(formattable result, format_context& context) const
      -> decltype(context.out());
};

template <>
struct fmt::formatter<simulator::protocol::ResumePhaseReply> {
  using formattable = simulator::protocol::ResumePhaseReply;

  constexpr auto parse(format_parse_context& ctx) { return ctx.begin(); }

  auto format(formattable reply, format_context& context) const
      -> decltype(context.out());
};

#endif  // SIMULATOR_PROTOCOL_ADMIN_TRADING_PHASE_HPP_
