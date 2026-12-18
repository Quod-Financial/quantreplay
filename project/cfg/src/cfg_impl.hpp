#ifndef SIMULATOR_CFG_SRC_CFG_IMPL_HPP_
#define SIMULATOR_CFG_SRC_CFG_IMPL_HPP_

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>

#include "cfg/api/cfg.hpp"
#include "core/tools/time.hpp"

namespace tinyxml2 {
class XMLElement;
class XMLNode;
}  // namespace tinyxml2

namespace simulator::cfg {

class ConfigurationImpl {
 public:
  static auto instance(bool mock = false, const std::string& path = {})
      -> ConfigurationImpl&;

  ConfigurationImpl() = default;

  explicit ConfigurationImpl(const std::string& path);

  DbConfiguration db;

  QuickFIXConfiguration quickfix;

  VenueConfiguration venue;

  LogConfiguration log;

  GeneratorConfiguration generator;

  HttpConfiguration http;

  std::optional<AdminOnlyConfiguration> admin_only;

  core::tz_us start_time;

 private:
  auto init_db_configuration(const tinyxml2::XMLElement* element) -> void;

  auto init_admin_only_configuration(std::uint16_t rest_port,
                                     const tinyxml2::XMLNode& root) -> void;

  auto init_quickfix_configuration(const tinyxml2::XMLElement* element) -> void;

  auto init_venue_configuration(const tinyxml2::XMLElement* element) -> void;

  auto init_log_configuration(const tinyxml2::XMLElement* element) -> void;

  auto init_generator_configuration(const tinyxml2::XMLElement* element)
      -> void;

  auto init_http_configuration(const tinyxml2::XMLElement* element) -> void;

  static std::unique_ptr<ConfigurationImpl> configuration_instance_;
  static std::once_flag config_init_flag_;
};

}  // namespace simulator::cfg

#endif  // SIMULATOR_CFG_SRC_CFG_IMPL_HPP_
