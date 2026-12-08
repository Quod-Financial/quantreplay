#include "ih/actions/ladder_actions.hpp"
#include "ih/ladders/ladder_book.hpp"
#include "log/logging.hpp"
#include "protocol/admin/ladder.hpp"

namespace simulator::trading_system::quoting_engine {

auto cancel_ladder(LadderBook& ladders,
                   const protocol::LadderCancellationRequest& request,
                   protocol::LadderCancellationReply& reply) -> void {
  using Result = protocol::LadderCancellationReply::Result;
  if (ladders.remove(request.ladder_id)) {
    log::info("cancelled quote `{}'", request.ladder_id);
    reply.result = Result::Cancelled;
  } else {
    reply.result = Result::LadderNotFound;
  }
}

}  // namespace simulator::trading_system::quoting_engine
