#ifndef SIMULATOR_HTTP_IH_CONTROLLERS_LADDER_CONTROLLER_HPP_
#define SIMULATOR_HTTP_IH_CONTROLLERS_LADDER_CONTROLLER_HPP_

#include <pistache/http_defs.h>

#include <optional>
#include <string>
#include <utility>

#include "core/domain/attributes.hpp"
#include "ih/marshalling/json/ladder.hpp"

namespace simulator::http {

class LadderController {
 public:
  using Result = std::pair<Pistache::Http::Code, std::string>;

  LadderController() = default;
  LadderController(const LadderController&) = default;
  LadderController(LadderController&&) noexcept = default;
  virtual ~LadderController() = default;

  auto operator=(const LadderController&) -> LadderController& = default;
  auto operator=(LadderController&&) noexcept -> LadderController& = default;

  [[nodiscard]]
  virtual auto publication_venue_id(const std::string& body) const
      -> std::optional<std::string> = 0;

  [[nodiscard]]
  virtual auto publish_ladder(const std::string& body) const -> Result = 0;

  [[nodiscard]]
  virtual auto cancel_ladder(const LadderId& ladder_id) const -> Result = 0;
};

class LadderControllerImpl final : public LadderController {
 public:
  [[nodiscard]]
  auto publication_venue_id(const std::string& body) const
      -> std::optional<std::string> override;

  [[nodiscard]]
  auto publish_ladder(const std::string& body) const -> Result override;

  [[nodiscard]]
  auto cancel_ladder(const LadderId& ladder_id) const -> Result override;

 private:
  [[nodiscard]]
  static auto publish(const json::LadderPublication& publication) -> Result;
};

}  // namespace simulator::http

#endif  // SIMULATOR_HTTP_IH_CONTROLLERS_LADDER_CONTROLLER_HPP_
