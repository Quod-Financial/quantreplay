#include "ih/platforms/admin_only_platform.hpp"

#include <utility>

#include "cfg/api/cfg.hpp"
#include "data_layer/api/database/context.hpp"
#include "http/http.hpp"
#include "log/logging.hpp"

namespace simulator {
namespace {

auto report_admin_only_mode(const cfg::AdminOnlyConfiguration& configuration)
    -> void {
  log::info(
      "the simulator instance runs in admin-only mode, it is not associated "
      "with any venue and serves REST requests on port {}",
      configuration.rest_port);
  if (const auto& path = configuration.ignored_quickfix_configuration) {
    log::warn(
        "the QuickFIX configuration `{}' is ignored because no FIX engine is "
        "started in admin-only mode",
        *path);
  }
  if (configuration.generator_configured) {
    log::warn(
        "the `generator' configuration is ignored because no order generator "
        "is started in admin-only mode");
  }
}

}  // namespace

AdminOnlyPlatform::AdminOnlyPlatform(
    data_layer::database::Context database,
    const cfg::AdminOnlyConfiguration& configuration)
    : http_server_{http::create_admin_only_http_server(
          std::move(database), configuration.rest_port)} {
  report_admin_only_mode(configuration);
}

auto AdminOnlyPlatform::launch() -> void {
  log::debug("launching admin-only platform");
  http::launch_http_server(http_server_);
  log::info("admin-only platform has been launched");
}

auto AdminOnlyPlatform::terminate() -> void {
  log::debug("terminating admin-only platform");
  http::terminate_http_server(http_server_);
  log::info("admin-only platform has been terminated");
}

}  // namespace simulator
