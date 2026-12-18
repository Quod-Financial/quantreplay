#include <fmt/chrono.h>
#include <fmt/format.h>

#include <string_view>

#include "core/common/name.hpp"
#include "core/common/std_formatter.hpp"
#include "core/tools/format.hpp"
#include "protocol/admin/generator.hpp"
#include "protocol/admin/ladder.hpp"
#include "protocol/admin/market_state.hpp"
#include "protocol/admin/trading_phase.hpp"

namespace protocol = simulator::protocol;

auto fmt::formatter<protocol::GenerationStatusReply::Status>::format(
    formattable status, format_context& context) const
    -> decltype(context.out()) {
  using base_formatter = formatter<std::string_view>;
  switch (status) {
    case formattable::Running:
      return base_formatter::format("Running", context);
    case formattable::Stopped:
      return base_formatter::format("Stopped", context);
  }
  return base_formatter::format("undefined", context);
}

auto fmt::formatter<protocol::GenerationStatusRequest>::format(
    [[maybe_unused]] const formattable& request, format_context& context) const
    -> decltype(context.out()) {
  return format_to(context.out(), "GenerationStatusRequest={{}}");
}

auto fmt::formatter<protocol::GenerationStatusReply>::format(
    const formattable& reply, format_context& context) const
    -> decltype(context.out()) {
  return format_to(context.out(),
                   "GenerationStatusReply={{ GenerationStatus={} }}",
                   reply.status);
}

auto fmt::formatter<protocol::StartGenerationReply::Result>::format(
    formattable result, format_context& context) const
    -> decltype(context.out()) {
  using base_formatter = formatter<std::string_view>;
  switch (result) {
    case formattable::Started:
      return base_formatter::format("Started", context);
    case formattable::ErrorOccurred:
      return base_formatter::format("ErrorOccurred", context);
  }
  return base_formatter::format("undefined", context);
}

auto fmt::formatter<protocol::StartGenerationRequest>::format(
    const formattable& request, format_context& context) const
    -> decltype(context.out()) {
  return format_to(
      context.out(), "StartGenerationRequest={{ seed={} }}", request.seed);
}

auto fmt::formatter<protocol::StartGenerationReply>::format(
    const formattable& reply, format_context& context) const
    -> decltype(context.out()) {
  return format_to(
      context.out(), "StartGenerationReply={{ Result={} }}", reply.result);
}

auto fmt::formatter<protocol::StopGenerationReply::Result>::format(
    formattable result, format_context& context) const
    -> decltype(context.out()) {
  using base_formatter = formatter<std::string_view>;
  switch (result) {
    case formattable::Stopped:
      return base_formatter::format("Stopped", context);
    case formattable::ErrorOccurred:
      return base_formatter::format("ErrorOccurred", context);
  }
  return base_formatter::format("undefined", context);
}

auto fmt::formatter<protocol::StopGenerationRequest>::format(
    [[maybe_unused]] const formattable& request, format_context& context) const
    -> decltype(context.out()) {
  return format_to(context.out(), "StopGenerationRequest={{}}");
}

auto fmt::formatter<protocol::StopGenerationReply>::format(
    const formattable& reply, format_context& context) const
    -> decltype(context.out()) {
  return format_to(
      context.out(), "StopGenerationReply={{ Result={} }}", reply.result);
}

auto fmt::formatter<protocol::HaltPhaseRequest>::format(
    formattable request, format_context& context) const
    -> decltype(context.out()) {
  return format_to(context.out(),
                   "HaltPhaseRequest={{ allow_cancels={} }}",
                   request.allow_cancels);
}

auto fmt::formatter<protocol::HaltPhaseReply::Result>::format(
    formattable result, format_context& context) const
    -> decltype(context.out()) {
  using base_formatter = formatter<std::string_view>;
  switch (result) {
    case formattable::Halted:
      return base_formatter::format("Halted", context);
    case formattable::AlreadyHaltedByRequest:
      return base_formatter::format("AlreadyHaltedByRequest", context);
    case formattable::NoActivePhase:
      return base_formatter::format("NoActivePhase", context);
    case formattable::UnableToHalt:
      return base_formatter::format("UnableToHalt", context);
    case formattable::AuctionInProgress:
      return base_formatter::format("AuctionInProgress", context);
  }
  return base_formatter::format("undefined", context);
}

auto fmt::formatter<protocol::HaltPhaseReply>::format(
    formattable reply, format_context& context) const
    -> decltype(context.out()) {
  return format_to(
      context.out(), "HaltPhaseReply={{ Result={} }}", reply.result);
}

auto fmt::formatter<protocol::ResumePhaseRequest::Auction>::format(
    const formattable& auction, format_context& context)
    -> decltype(context.out()) {
  return format_to(context.out(),
                   "{{ end_time={}, end_time_range={} }}",
                   auction.end_time,
                   auction.end_time_range);
}

auto fmt::formatter<protocol::ResumePhaseRequest>::format(
    const formattable& request, format_context& context) const
    -> decltype(context.out()) {
  return format_to(
      context.out(), "ResumePhaseRequest={{ auction={} }}", request.auction);
}

auto fmt::formatter<protocol::ResumePhaseReply::Result>::format(
    formattable result, format_context& context) const
    -> decltype(context.out()) {
  using base_formatter = formatter<std::string_view>;
  switch (result) {
    case formattable::Resumed:
      return base_formatter::format("Resumed", context);
    case formattable::NoRequestedHalt:
      return base_formatter::format("NoRequestedHalt", context);
    case formattable::AuctionInProgress:
      return base_formatter::format("AuctionInProgress", context);
    case formattable::AuctionNotAllowedFromTradeAtLast:
      return base_formatter::format("AuctionNotAllowedFromTradeAtLast",
                                    context);
    case formattable::AuctionEndTimeNotInFuture:
      return base_formatter::format("AuctionEndTimeNotInFuture", context);
  }
  return base_formatter::format("undefined", context);
}

auto fmt::formatter<protocol::ResumePhaseReply>::format(
    formattable reply, format_context& context) const
    -> decltype(context.out()) {
  return format_to(
      context.out(), "ResumePhaseReply={{ Result={} }}", reply.result);
}

auto fmt::formatter<protocol::StoreMarketStateRequest>::format(
    [[maybe_unused]] formattable request, format_context& context) const
    -> decltype(context.out()) {
  return format_to(context.out(), "StoreMarketStateRequest={{}}");
}

auto fmt::formatter<protocol::StoreMarketStateReply>::format(
    formattable reply, format_context& context) const
    -> decltype(context.out()) {
  return format_to(
      context.out(), "StoreMarketStateReply={{ Result={} }}", reply.result);
}

auto fmt::formatter<protocol::RecoverMarketStateRequest>::format(
    [[maybe_unused]] formattable reply, format_context& context) const
    -> decltype(context.out()) {
  return format_to(context.out(), "RecoverMarketStateRequest={{}}");
}

auto fmt::formatter<protocol::RecoverMarketStateReply>::format(
    formattable reply, format_context& context) const
    -> decltype(context.out()) {
  return format_to(context.out(),
                   "RecoverMarketStateReply={{ Result={}, ErrorMessage={} }}",
                   reply.result,
                   reply.error_message);
}

auto fmt::formatter<protocol::LadderLevel>::format(const formattable& entry,
                                                   format_context& context)
    -> decltype(context.out()) {
  using simulator::core::name_of;
  return format_to(context.out(),
                   "LadderLevel={{ {}={}, {}={} }}",
                   name_of(entry.price),
                   entry.price,
                   name_of(entry.quantity),
                   entry.quantity);
}

auto fmt::formatter<protocol::LadderPublicationRequest>::format(
    const formattable& request, format_context& context)
    -> decltype(context.out()) {
  using simulator::core::format_collection;
  return format_to(context.out(),
                   "LadderPublicationRequest={{ {}, Bids={}, Asks={} }}",
                   request.instrument,
                   format_collection(request.bids),
                   format_collection(request.asks));
}

auto fmt::formatter<protocol::LadderPublicationReply::Result>::format(
    formattable result, format_context& context) const
    -> decltype(context.out()) {
  using base_formatter = formatter<std::string_view>;
  switch (result) {
    case formattable::Published:
      return base_formatter::format("Published", context);
    case formattable::ListingNotFound:
      return base_formatter::format("ListingNotFound", context);
    case formattable::AmbiguousListing:
      return base_formatter::format("AmbiguousListing", context);
    case formattable::InvalidRequest:
      return base_formatter::format("InvalidRequest", context);
  }
  return base_formatter::format("undefined", context);
}

auto fmt::formatter<protocol::LadderPublicationReply>::format(
    const formattable& reply, format_context& context)
    -> decltype(context.out()) {
  return format_to(
      context.out(),
      "LadderPublicationReply={{ Result={}, LadderId={}, ErrorMessage={} }}",
      reply.result,
      reply.ladder_id,
      reply.error_message);
}

auto fmt::formatter<protocol::LadderCancellationRequest>::format(
    const formattable& request, format_context& context)
    -> decltype(context.out()) {
  using simulator::core::name_of;
  return format_to(context.out(),
                   "LadderCancellationRequest={{ {}={} }}",
                   name_of(request.ladder_id),
                   request.ladder_id);
}

auto fmt::formatter<protocol::LadderCancellationReply::Result>::format(
    formattable result, format_context& context) const
    -> decltype(context.out()) {
  using base_formatter = formatter<std::string_view>;
  switch (result) {
    case formattable::Cancelled:
      return base_formatter::format("Cancelled", context);
    case formattable::LadderNotFound:
      return base_formatter::format("LadderNotFound", context);
  }
  return base_formatter::format("undefined", context);
}

auto fmt::formatter<protocol::LadderCancellationReply>::format(
    const formattable& reply, format_context& context)
    -> decltype(context.out()) {
  return format_to(
      context.out(), "LadderCancellationReply={{ Result={} }}", reply.result);
}
