#ifndef SIMULATOR_APP_IH_PLATFORMS_ADMIN_ONLY_PLATFORM_HPP_
#define SIMULATOR_APP_IH_PLATFORMS_ADMIN_ONLY_PLATFORM_HPP_

#include "cfg/api/cfg.hpp"
#include "data_layer/api/database/context.hpp"
#include "http/http.hpp"
#include "ih/platforms/platform.hpp"

namespace simulator {

class AdminOnlyPlatform final : public Platform {
 public:
  explicit AdminOnlyPlatform(data_layer::database::Context database,
                             const cfg::AdminOnlyConfiguration& configuration);
  AdminOnlyPlatform(const AdminOnlyPlatform&) = delete;
  AdminOnlyPlatform(AdminOnlyPlatform&&) noexcept = default;
  ~AdminOnlyPlatform() override = default;

  auto operator=(const AdminOnlyPlatform&) -> AdminOnlyPlatform& = delete;
  auto operator=(AdminOnlyPlatform&&) noexcept -> AdminOnlyPlatform& = default;

  auto launch() -> void override;

  auto terminate() -> void override;

 private:
  http::Server http_server_;
};

}  // namespace simulator

#endif  // SIMULATOR_APP_IH_PLATFORMS_ADMIN_ONLY_PLATFORM_HPP_
