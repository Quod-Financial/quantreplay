#ifndef SIMULATOR_TRADING_SYSTEM_TESTS_MOCKS_LADDER_PUBLISHING_ENGINE_MOCK_HPP_
#define SIMULATOR_TRADING_SYSTEM_TESTS_MOCKS_LADDER_PUBLISHING_ENGINE_MOCK_HPP_

#include <gmock/gmock.h>

#include "common/ladder_publishing_engine.hpp"

namespace simulator::trading_system::test {

struct LadderPublishingEngineMock : LadderPublishingEngine {
  // clang-format off
  MOCK_METHOD(void, execute, (const protocol::LadderPublicationRequest&, protocol::LadderPublicationReply&), (override));
  MOCK_METHOD(void, execute, (const protocol::LadderCancellationRequest&, protocol::LadderCancellationReply&), (override));
  // clang-format on
};

}  // namespace simulator::trading_system::test

#endif  // SIMULATOR_TRADING_SYSTEM_TESTS_MOCKS_LADDER_PUBLISHING_ENGINE_MOCK_HPP_
