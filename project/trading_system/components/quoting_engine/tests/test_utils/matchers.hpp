#ifndef SIMULATOR_QUOTING_ENGINE_TESTS_TEST_UTILS_MATCHERS_HPP_
#define SIMULATOR_QUOTING_ENGINE_TESTS_TEST_UTILS_MATCHERS_HPP_

#include <gmock/gmock.h>

namespace simulator::trading_system::quoting_engine::test {

// NOLINTBEGIN(modernize-use-trailing-return-type,cppcoreguidelines-avoid-const-or-ref-data-members)
MATCHER_P(FailsWith, error, "fails with " + ::testing::PrintToString(error)) {
  if (arg.has_value()) {
    *result_listener << "which succeeded";
    return false;
  }
  *result_listener << "which failed with "
                   << ::testing::PrintToString(arg.error());
  return arg.error() == error;
}
// NOLINTEND(modernize-use-trailing-return-type,cppcoreguidelines-avoid-const-or-ref-data-members)

}  // namespace simulator::trading_system::quoting_engine::test

#endif  // SIMULATOR_QUOTING_ENGINE_TESTS_TEST_UTILS_MATCHERS_HPP_
