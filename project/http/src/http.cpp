#include "http/http.hpp"

#include <pistache/http_headers.h>

#include <concepts>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "cfg/api/cfg.hpp"
#include "core/version.hpp"
#include "data_layer/api/data_access_layer.hpp"
#include "data_layer/api/exceptions/exceptions.hpp"
#include "ih/config_provider.hpp"
#include "ih/controllers/app_controller.hpp"
#include "ih/controllers/fix_session_controller.hpp"
#include "ih/current_venue.hpp"
#include "ih/data_bridge/fix_session_accessor.hpp"
#include "ih/data_bridge/venue_accessor.hpp"
#include "ih/headers/x_api_version.hpp"
#include "ih/router.hpp"
#include "ih/server.hpp"
#include "ih/utils/host_resolver.hpp"
#include "log/logging.hpp"

namespace database = simulator::data_layer::database;

namespace Pistache::Http::Header {
namespace {

using simulator::http::XApiVersion;

RegisterHeader(XApiVersion);

}  // namespace
}  // namespace Pistache::Http::Header

namespace simulator::http {
namespace {

[[nodiscard]] auto retrieve_configured_http_port(const data_layer::Venue& venue)
    -> std::uint16_t {
  log::debug("selecting http port from `{}' venue record", venue.venue_id());

  const std::optional<std::uint16_t> assigned_port = venue.rest_port();
  if (assigned_port.has_value()) {
    log::debug("http server port is {}", *assigned_port);
    return *assigned_port;
  }

  throw std::runtime_error(
      "http (rest) port is not specified in currently simulated venue "
      "database record");
}

[[nodiscard]]
auto create_router(
    database::Context database,
    std::uint16_t rest_port,
    const std::shared_ptr<ConfigProvider>& config_provider,
    const std::shared_ptr<data_bridge::VenueAccessor>& venue_accessor,
    const std::optional<CurrentVenue>& current_venue)
    -> std::shared_ptr<Router> {
  const auto venue_id = current_venue.has_value()
                            ? std::make_optional(current_venue->id)
                            : std::nullopt;

  auto listing_accessor =
      std::make_unique<data_bridge::DataLayerListingAccessor>(database);
  auto setting_accessor =
      std::make_shared<data_bridge::DataLayerSettingAccessor>(database);

  auto datasource_controller = std::make_shared<DatasourceController>(
      std::make_unique<data_bridge::DataLayerDatasourceAccessor>(database));

  auto listing_controller = std::make_shared<ListingController>(
      std::move(listing_accessor),
      std::make_unique<data_bridge::DataLayerDatasourceAccessor>(database),
      venue_accessor);

  auto price_seed_controller = std::make_shared<PriceSeedController>(
      std::make_unique<data_bridge::DataLayerPriceSeedAccessor>(
          std::move(database)),
      setting_accessor);
  auto setting_controller =
      std::make_shared<SettingController>(setting_accessor);

  auto generator_controller = std::make_shared<GeneratorControllerImpl>();
  auto trading_controller = std::make_shared<TradingControllerImpl>();

  auto venue_controller = std::make_shared<VenueController>(venue_accessor);

  auto redirector = std::make_shared<redirect::RedirectionProcessorImpl>(
      venue_accessor, venue_id, rest_port);

  auto ladder_controller = std::make_shared<LadderControllerImpl>();

  auto get_processor = std::make_shared<GetProcessorImpl>(venue_accessor,
                                                          redirector,
                                                          datasource_controller,
                                                          listing_controller,
                                                          price_seed_controller,
                                                          setting_controller,
                                                          venue_controller,
                                                          config_provider,
                                                          current_venue);
  auto head_processor = std::make_shared<HeadProcessorImpl>(
      redirector, config_provider, venue_id);

  auto post_processor =
      std::make_shared<PostProcessorImpl>(redirector,
                                          datasource_controller,
                                          std::move(generator_controller),
                                          listing_controller,
                                          price_seed_controller,
                                          ladder_controller,
                                          setting_controller,
                                          trading_controller,
                                          venue_controller,
                                          current_venue);
  auto put_processor = std::make_shared<PutProcessorImpl>(datasource_controller,
                                                          listing_controller,
                                                          price_seed_controller,
                                                          setting_controller,
                                                          trading_controller,
                                                          venue_controller);

  auto delete_processor =
      std::make_shared<DeleteProcessorImpl>(std::move(redirector),
                                            price_seed_controller,
                                            std::move(ladder_controller),
                                            current_venue);

  return std::make_shared<Router>(std::move(get_processor),
                                  std::move(head_processor),
                                  std::move(post_processor),
                                  std::move(put_processor),
                                  std::move(delete_processor));
}

[[nodiscard]]
auto create_venue_server(
    database::Context database,
    ControlCallbacks callbacks,
    const std::vector<core::FixSessionSettings>& session_settings)
    -> std::unique_ptr<Server::Implementation> {
  const std::string& venue_id = cfg::venue().name;
  const std::uint16_t rest_port = retrieve_configured_http_port(
      data_layer::select_simulated_venue(database));

  auto venue_accessor =
      std::make_shared<data_bridge::DataLayerVenueAccessor>(database);
  auto config_provider = std::make_shared<ConfigProviderImpl>(
      RuntimeConfiguration{.venue_start_time = cfg::start_time(),
                           .version = std::string{core::version()},
                           .session_settings = session_settings});
  const std::optional<CurrentVenue> current_venue{
      std::in_place,
      venue_id,
      std::make_shared<AppControllerImpl>(
          venue_accessor, venue_id, std::move(callbacks)),
      std::make_shared<FixSessionControllerImpl>(
          std::make_shared<data_bridge::DataLayerFixSessionAccessor>(database),
          venue_id,
          config_provider,
          resolve_host_ip())};

  return std::make_unique<Server::Implementation>(
      rest_port,
      create_router(std::move(database),
                    rest_port,
                    config_provider,
                    venue_accessor,
                    current_venue),
      current_venue);
}

[[nodiscard]]
auto create_admin_only_server(database::Context database,
                              std::uint16_t rest_port)
    -> std::unique_ptr<Server::Implementation> {
  auto venue_accessor =
      std::make_shared<data_bridge::DataLayerVenueAccessor>(database);
  return std::make_unique<Server::Implementation>(
      rest_port,
      create_router(std::move(database),
                    rest_port,
                    std::make_shared<ConfigProviderImpl>(RuntimeConfiguration{
                        .venue_start_time = cfg::start_time(),
                        .version = std::string{core::version()},
                        .session_settings = {}}),
                    venue_accessor,
                    std::nullopt),
      std::nullopt);
}

template <std::invocable ServerCreator>
[[nodiscard]]
auto create_server_implementation(const ServerCreator& create_server)
    -> std::unique_ptr<Server::Implementation> {
  try {
    return create_server();
  } catch (const data_layer::ConnectionFailure&) {
    // preserve the type for retry
    throw;
  } catch (const std::exception& exception) {
    log::err("failed to create http server, an error occurred: {}",
             exception.what());
  } catch (...) {
    log::err("failed to create http server, unknown error occurred");
  }
  throw std::runtime_error("failed to create http server");
}

auto launch_server(Server::Implementation& server) -> void {
  try {
    server.launch();
    return;
  } catch (const std::exception& exception) {
    log::err("failed to launch http server, an error occurred: {}",
             exception.what());
  } catch (...) {
    log::err("failed to launch http server, unknown error occurred");
  }
  throw std::runtime_error("failed to launch http server");
}

auto terminate_server(Server::Implementation& server) noexcept -> void {
  try {
    server.terminate();
  } catch (const std::exception& exception) {
    log::err("failed to terminate http server, an error occurred: {}",
             exception.what());
  } catch (...) {
    log::err("failed to terminate http server, unknown error occurred");
  }
}

}  // namespace

Server::Server(std::unique_ptr<Implementation> impl) noexcept
    : impl_(std::move(impl)) {}

Server::Server(simulator::http::Server&&) noexcept = default;

Server::~Server() noexcept = default;

auto Server::operator=(simulator::http::Server&&) noexcept -> Server& = default;

auto Server::implementation() noexcept -> Implementation& {
  if (impl_) [[likely]] {
    return *impl_;
  }

  log::err(
      "http server is not allocated/initialized, this may indicate "
      "a critical bug in the component, can not continue program execution, "
      "aborting...");

  std::abort();
}

Server::Implementation::Implementation(
    std::uint16_t accept_port,
    const std::shared_ptr<Pistache::Http::Handler>& handler,
    std::optional<CurrentVenue> current_venue)
    : endpoint_{create_endpoint(accept_port)},
      current_venue_{std::move(current_venue)} {
  endpoint_->setHandler(handler);
}

auto Server::Implementation::launch() -> void { endpoint_->serveThreaded(); }

auto Server::Implementation::terminate() -> void { endpoint_->shutdown(); }

auto Server::Implementation::react_on(
    const protocol::SessionConnectedEvent& event) -> void {
  log::info("http server notified about trading session connection: {}", event);
  if (current_venue_.has_value()) [[likely]] {
    current_venue_->fix_session_controller->handle(event);
  }
}

auto Server::Implementation::react_on(
    const protocol::SessionTerminatedEvent& event) -> void {
  log::info("http server notified about trading session termination: {}",
            event);
  if (current_venue_.has_value()) [[likely]] {
    current_venue_->fix_session_controller->handle(event);
  }
}

auto Server::Implementation::create_endpoint(std::uint16_t accept_port)
    -> std::unique_ptr<Pistache::Http::Endpoint> {
  log::debug("creating http server endpoint");

  const Pistache::Address address{Pistache::Ipv4::any(), accept_port};
  const auto options = Pistache::Http::Endpoint::options().threads(1).flags(
      Pistache::Tcp::Options::ReuseAddr);

  auto endpoint = std::make_unique<Pistache::Http::Endpoint>(address);
  endpoint->init(options);
  log::info("created http endpoint configured to listen on port {}",
            accept_port);

  return endpoint;
}

auto create_http_server(
    database::Context database,
    ControlCallbacks callbacks,
    const std::vector<core::FixSessionSettings>& session_settings) -> Server {
  log::debug("creating http server");
  Server server{create_server_implementation([&] {
    return create_venue_server(
        std::move(database), std::move(callbacks), session_settings);
  })};
  log::info("http server has been created");
  return server;
}

auto create_admin_only_http_server(database::Context database,
                                   std::uint16_t rest_port) -> Server {
  log::debug("creating http server of admin-only instance");
  Server server{create_server_implementation([&] {
    return create_admin_only_server(std::move(database), rest_port);
  })};
  log::info("http server of admin-only instance has been created");
  return server;
}

auto launch_http_server(Server& server) -> void {
  log::debug("launching http server");
  launch_server(server.implementation());
  log::info("http server has been launched");
}

auto terminate_http_server(Server& server) noexcept -> void {
  log::debug("terminating http server");
  terminate_server(server.implementation());
  log::info("http server has been terminated");
}

auto react_on(const protocol::SessionConnectedEvent& event, Server& server)
    -> void {
  log::debug("called procedure to react on SessionConnectedEvent");
  server.implementation().react_on(event);
}

auto react_on(const protocol::SessionTerminatedEvent& event, Server& server)
    -> void {
  log::debug("called procedure to react on SessionTerminatedEvent");
  server.implementation().react_on(event);
}

}  // namespace simulator::http