#ifndef SIMULATOR_TRADING_SYSTEM_COMPONENTS_COMMON_LADDER_PUBLISHING_ENGINE_HPP_
#define SIMULATOR_TRADING_SYSTEM_COMPONENTS_COMMON_LADDER_PUBLISHING_ENGINE_HPP_

#include "protocol/admin/ladder.hpp"

namespace simulator::trading_system {

class LadderPublishingEngine {
 public:
  LadderPublishingEngine() = default;
  LadderPublishingEngine(const LadderPublishingEngine&) = delete;
  LadderPublishingEngine(LadderPublishingEngine&&) = delete;
  virtual ~LadderPublishingEngine() = default;

  auto operator=(const LadderPublishingEngine&)
      -> LadderPublishingEngine& = delete;
  auto operator=(LadderPublishingEngine&&) -> LadderPublishingEngine& = delete;

  virtual auto execute(const protocol::LadderPublicationRequest& request,
                       protocol::LadderPublicationReply& reply) -> void = 0;

  virtual auto execute(const protocol::LadderCancellationRequest& request,
                       protocol::LadderCancellationReply& reply) -> void = 0;
};

}  // namespace simulator::trading_system

#endif  // SIMULATOR_TRADING_SYSTEM_COMPONENTS_COMMON_LADDER_PUBLISHING_ENGINE_HPP_
