#include "src/cfg_impl.hpp"

#include <date/tz.h>
#include <fmt/format.h>
#include <tinyxml2.h>

#include <charconv>
#include <cstdint>
#include <exception>
#include <iostream>
#include <mutex>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string_view>
#include <system_error>

#include "api/cfg.hpp"
#include "core/tools/time.hpp"
#include "core/tools/trim.hpp"

namespace simulator::cfg {
namespace {

[[noreturn]]
auto configuration_parsing_error(const std::string& token) -> void {
  throw std::runtime_error(
      fmt::format("Could not find \"{}\" token in configuration", token));
}

auto set_config(const tinyxml2::XMLElement* element,
                std::string& value,
                const std::string& config_token,
                bool warn = true) -> bool {
  auto* child_element = element->FirstChildElement(config_token.c_str());
  if (child_element != nullptr) {
    value = child_element->GetText();
    return true;
  }

  if (warn) {
    configuration_parsing_error(config_token);
  }
  return false;
}

auto set_config(const tinyxml2::XMLElement* element,
                int& value,
                const std::string& config_token,
                bool warn = true) -> void {
  std::string value_str;
  if (set_config(element, value_str, config_token, warn)) {
    value = std::stoi(value_str);
  }
}

auto set_config(const tinyxml2::XMLElement* element,
                bool& value,
                const std::string& config_token,
                bool warn = true) -> void {
  constexpr std::string_view cfg_true_value{"true"};
  constexpr std::string_view cfg_false_value{"false"};

  std::string_view configured_value;
  if (element != nullptr) {
    const auto* config = element->FirstChildElement(config_token.c_str());

    if (config != nullptr) {
      configured_value = config->GetText();
    }
  }

  if (configured_value == cfg_true_value) {
    value = true;
  } else if (configured_value == cfg_false_value) {
    value = false;
  } else if (warn) {
    configuration_parsing_error(config_token);
  }
}

[[nodiscard]]
auto text_of(const tinyxml2::XMLElement& element) -> std::string_view {
  const char* const text = element.GetText();
  return text == nullptr ? std::string_view{} : std::string_view{text};
}

[[nodiscard]]
auto parse_rest_port(std::string_view text) -> std::uint16_t {
  constexpr std::string_view XmlWhitespaces{" \t\r\n"};
  const auto number = core::trim(text, XmlWhitespaces);
  const char* const number_begin = number.data();
  const char* const number_end = number.data() + number.size();
  std::uint16_t port = 0;
  const auto [last, error] = std::from_chars(number_begin, number_end, port);
  if (error != std::errc{} || last != number_end || port == 0) {
    throw std::runtime_error{
        fmt::format("invalid value `{}' of the `port' setting of `http', "
                    "a whole number from 1 to 65535 is expected",
                    text)};
  }
  return port;
}

[[nodiscard]]
auto read_rest_port(const tinyxml2::XMLElement* http_element)
    -> std::optional<std::uint16_t> {
  const auto* port_element = http_element == nullptr
                                 ? nullptr
                                 : http_element->FirstChildElement("port");
  if (port_element == nullptr) {
    return std::nullopt;
  }
  return std::make_optional(parse_rest_port(text_of(*port_element)));
}

}  // namespace

void init() { ConfigurationImpl::instance(true); }

void init(const std::string& path) { ConfigurationImpl::instance(false, path); }

auto db() -> const DbConfiguration& { return ConfigurationImpl::instance().db; }

auto quickfix() -> const QuickFIXConfiguration& {
  return ConfigurationImpl::instance().quickfix;
}

auto venue() -> const VenueConfiguration& {
  return ConfigurationImpl::instance().venue;
}

auto log() -> const LogConfiguration& {
  return ConfigurationImpl::instance().log;
}

auto generator() -> const GeneratorConfiguration& {
  return ConfigurationImpl::instance().generator;
}

auto http() -> const HttpConfiguration& {
  return ConfigurationImpl::instance().http;
}

auto admin_only() -> const std::optional<AdminOnlyConfiguration>& {
  return ConfigurationImpl::instance().admin_only;
}

auto start_time() -> const core::tz_us& {
  return ConfigurationImpl::instance().start_time;
}

auto ConfigurationImpl::instance(bool mock, const std::string& path)
    -> ConfigurationImpl& {
  std::call_once(config_init_flag_, [mock, &path]() -> void {
    configuration_instance_ = mock ? std::make_unique<ConfigurationImpl>()
                                   : std::make_unique<ConfigurationImpl>(path);
  });

  if (configuration_instance_) {
    return *configuration_instance_;
  }

  std::cerr << "[BUG]: Configuration error: configuration is expected to be "
               "initialized, but a configuration instance does not exist. "
               "Terminating program."
            << std::endl;

  std::terminate();
}

ConfigurationImpl::ConfigurationImpl(const std::string& path) {
  tinyxml2::XMLDocument xml_doc;
  if (xml_doc.LoadFile(path.c_str()) != tinyxml2::XML_SUCCESS) {
    throw std::runtime_error(
        fmt::format("Could not find config token: {}", xml_doc.ErrorStr()));
  }

  tinyxml2::XMLNode* root = xml_doc.FirstChildElement("mktsimulator");
  if (root == nullptr) {
    throw std::runtime_error("Unable to extract config root");
  }

  auto* database_element = root->FirstChildElement("database");
  init_db_configuration(database_element);

  auto* http_element = root->FirstChildElement("http");
  if (const auto rest_port = read_rest_port(http_element)) {
    init_admin_only_configuration(*rest_port, *root);
  } else {
    init_quickfix_configuration(root->FirstChildElement("config"));
    init_venue_configuration(root->FirstChildElement("venue"));
    init_generator_configuration(root->FirstChildElement("generator"));
  }

  auto* logger_element = root->FirstChildElement("logger");
  init_log_configuration(logger_element);

  init_http_configuration(http_element);

  start_time =
      core::get_current_tz_time(core::TzClock{date::current_zone()->name()});
}

auto ConfigurationImpl::init_db_configuration(
    const tinyxml2::XMLElement* element) -> void {
  if (element == nullptr) {
    throw std::runtime_error("Could not find database token in configuration");
  }

  set_config(element, db.name, "name");
  set_config(element, db.user, "user");
  set_config(element, db.password, "password");
  set_config(element, db.host, "host", false);
  set_config(element, db.port, "port");
}

auto ConfigurationImpl::init_admin_only_configuration(
    std::uint16_t rest_port, const tinyxml2::XMLNode& root) -> void {
  if (root.FirstChildElement("venue") != nullptr) {
    throw std::runtime_error{
        "`venue' and the `port' setting of `http' cannot both be configured: "
        "an instance with a REST port in its configuration is admin-only and "
        "simulates no venue"};
  }

  const auto* quickfix_element = root.FirstChildElement("config");
  admin_only = AdminOnlyConfiguration{
      .rest_port = rest_port,
      .ignored_quickfix_configuration =
          quickfix_element == nullptr
              ? std::nullopt
              : std::make_optional<std::string>(text_of(*quickfix_element)),
      .generator_configured = root.FirstChildElement("generator") != nullptr};
}

auto ConfigurationImpl::init_quickfix_configuration(
    const tinyxml2::XMLElement* element) -> void {
  if (element == nullptr) {
    configuration_parsing_error("config");
  }

  quickfix.session_settings = text_of(*element);
}

auto ConfigurationImpl::init_venue_configuration(
    const tinyxml2::XMLElement* element) -> void {
  if (element == nullptr) {
    configuration_parsing_error("venue");
  }

  venue.name = element->GetText();
}

auto ConfigurationImpl::init_log_configuration(
    const tinyxml2::XMLElement* element) -> void {
  if (element == nullptr) {
    configuration_parsing_error("logger");
  }

  set_config(element, log.level, "level");
  set_config(element, log.max_size, "maxSize");
  set_config(element, log.max_files, "maxFiles");

  if (log.max_files <= 0 || log.max_size <= 0) {
    throw std::runtime_error(
        "maxSize and maxFiles must be integer value greater than 0");
  }
  log.max_files--;
}

auto ConfigurationImpl::init_generator_configuration(
    const tinyxml2::XMLElement* element) -> void {
  if (element == nullptr) {
    return;
  }

  set_config(element, generator.enable_tracing, "enableTracing", false);
}

auto ConfigurationImpl::init_http_configuration(
    const tinyxml2::XMLElement* element) -> void {
  if (element == nullptr) {
    return;
  }

  {
    std::string peer_resolution;
    set_config(element, peer_resolution, "peerHostResolution", false);

    if (!peer_resolution.empty()) {
      if (peer_resolution == "localhost") {
        http.peer_resolution = HttpConfiguration::PeerHostResolution::Localhost;
      } else if (peer_resolution == "venue") {
        http.peer_resolution = HttpConfiguration::PeerHostResolution::VenueId;
      } else {
        throw std::runtime_error(
            "unknown value for peerHostResolution config token");
      }
    }
  }

  set_config(element, http.check_api_version, "checkApiVersion", false);
}

std::unique_ptr<ConfigurationImpl> ConfigurationImpl::configuration_instance_{
    nullptr};

std::once_flag ConfigurationImpl::config_init_flag_;

}  // namespace simulator::cfg
