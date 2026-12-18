#ifndef SIMULATOR_TRADING_SYSTEM_COMPONENTS_QUOTING_ENGINE_LADDER_ID_GENERATOR_HPP_
#define SIMULATOR_TRADING_SYSTEM_COMPONENTS_QUOTING_ENGINE_LADDER_ID_GENERATOR_HPP_

#include <mutex>

#include "core/domain/attributes.hpp"
#include "idgen/order_id.hpp"

namespace simulator::trading_system::quoting_engine {

class LadderIdGenerator final {
 public:
  LadderIdGenerator() = default;
  LadderIdGenerator(const LadderIdGenerator&) = delete;
  LadderIdGenerator(LadderIdGenerator&&) = delete;
  ~LadderIdGenerator() = default;

  auto operator=(const LadderIdGenerator&) -> LadderIdGenerator& = delete;
  auto operator=(LadderIdGenerator&&) -> LadderIdGenerator& = delete;

  [[nodiscard]]
  auto generate() -> LadderId;

 private:
  std::mutex mutex_;
  idgen::OrderIdContext context_{idgen::make_order_id_generation_ctx()};
};

}  // namespace simulator::trading_system::quoting_engine

#endif  // SIMULATOR_TRADING_SYSTEM_COMPONENTS_QUOTING_ENGINE_LADDER_ID_GENERATOR_HPP_
