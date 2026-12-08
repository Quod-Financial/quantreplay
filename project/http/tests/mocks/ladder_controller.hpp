#ifndef SIMULATOR_HTTP_TESTS_MOCKS_LADDER_CONTROLLER_HPP_
#define SIMULATOR_HTTP_TESTS_MOCKS_LADDER_CONTROLLER_HPP_

#include <gmock/gmock.h>

#include <optional>
#include <string>

#include "core/domain/attributes.hpp"
#include "ih/controllers/ladder_controller.hpp"

namespace simulator::http::test::mock {

class LadderController : public http::LadderController {
 public:
  MOCK_METHOD(std::optional<std::string>,
              publication_venue_id,
              (const std::string& body),
              (const, override));

  MOCK_METHOD(Result,
              publish_ladder,
              (const std::string& body),
              (const, override));

  MOCK_METHOD(Result,
              cancel_ladder,
              (const LadderId& ladder_id),
              (const, override));
};

}  // namespace simulator::http::test::mock

#endif  // SIMULATOR_HTTP_TESTS_MOCKS_LADDER_CONTROLLER_HPP_
