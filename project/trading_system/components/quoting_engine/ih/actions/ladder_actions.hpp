#ifndef SIMULATOR_QUOTING_ENGINE_IH_ACTIONS_LADDER_ACTIONS_HPP_
#define SIMULATOR_QUOTING_ENGINE_IH_ACTIONS_LADDER_ACTIONS_HPP_

#include "idgen/order_id.hpp"
#include "ih/ladders/ladder_book.hpp"
#include "ih/ladders/ladder_validator.hpp"
#include "ih/market_data/ladder_streamer.hpp"
#include "protocol/admin/ladder.hpp"
#include "protocol/app/order_placement_request.hpp"

namespace simulator::trading_system::quoting_engine {

auto execute_order(LadderBook& ladders,
                   idgen::OrderIdContext& order_ids,
                   const protocol::OrderPlacementRequest& request) -> void;

auto publish_ladder(LadderBook& ladders,
                    const LadderValidator& validator,
                    const LadderStreamer& streamer,
                    const protocol::LadderPublicationRequest& request,
                    protocol::LadderPublicationReply& reply) -> void;

auto cancel_ladder(LadderBook& ladders,
                   const protocol::LadderCancellationRequest& request,
                   protocol::LadderCancellationReply& reply) -> void;

}  // namespace simulator::trading_system::quoting_engine

#endif  // SIMULATOR_QUOTING_ENGINE_IH_ACTIONS_LADDER_ACTIONS_HPP_
