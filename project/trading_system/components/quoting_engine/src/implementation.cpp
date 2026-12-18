#include "ih/implementation.hpp"

#include <utility>

#include "core/domain/market_phase.hpp"
#include "ih/actions/ladder_actions.hpp"
#include "log/logging.hpp"
#include "middleware/routing/trading_reply_channel.hpp"

namespace simulator::trading_system::quoting_engine {

QuotingEngine::Implementation::Implementation(
    const Instrument& instrument,
    std::shared_ptr<LadderIdGenerator> ladder_id_generator)
    : security_status_{MarketPhase::open(), *this},
      ladder_validator_{instrument},
      ladders_{std::move(ladder_id_generator)} {}

auto QuotingEngine::Implementation::process(
    const protocol::OrderPlacementRequest& request) -> void {
  execute_order(ladders_, order_id_context_, request);
}

auto QuotingEngine::Implementation::process(
    const protocol::MarketDataRequest& request) -> void {
  ladder_streamer_.process(request, ladders_.latest());
}

auto QuotingEngine::Implementation::process(
    const protocol::SecurityStatusRequest& request) -> void {
  security_status_.process(request);
}

auto QuotingEngine::Implementation::process(
    const protocol::LadderPublicationRequest& request,
    protocol::LadderPublicationReply& reply) -> void {
  publish_ladder(ladders_, ladder_validator_, ladder_streamer_, request, reply);
}

auto QuotingEngine::Implementation::process(
    const protocol::LadderCancellationRequest& request,
    protocol::LadderCancellationReply& reply) -> void {
  cancel_ladder(ladders_, request, reply);
}

auto QuotingEngine::Implementation::handle(
    const protocol::SessionTerminatedEvent& event) -> void {
  security_status_.unsubscribe(event.session);
  ladder_streamer_.unsubscribe(event.session);
}

auto QuotingEngine::Implementation::send(protocol::SecurityStatus status)
    -> void {
  log::debug("sending - {}", status);
  middleware::send_trading_reply(std::move(status));
}

auto QuotingEngine::Implementation::send(protocol::BusinessMessageReject reject)
    -> void {
  log::debug("sending - {}", reject);
  middleware::send_trading_reply(std::move(reject));
}

}  // namespace simulator::trading_system::quoting_engine
