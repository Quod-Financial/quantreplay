#ifndef SIMULATOR_HTTP_IH_SERVER_HPP_
#define SIMULATOR_HTTP_IH_SERVER_HPP_

#include <pistache/endpoint.h>
#include <pistache/http.h>

#include <cstdint>
#include <memory>
#include <optional>

#include "http/http.hpp"
#include "ih/current_venue.hpp"
#include "protocol/app/session_connected_event.hpp"
#include "protocol/app/session_terminated_event.hpp"

namespace simulator::http {

struct Server::Implementation {
 public:
  Implementation(std::uint16_t accept_port,
                 const std::shared_ptr<Pistache::Http::Handler>& handler,
                 std::optional<CurrentVenue> current_venue);

  auto launch() -> void;

  auto terminate() -> void;

  auto react_on(const protocol::SessionConnectedEvent& event) -> void;

  auto react_on(const protocol::SessionTerminatedEvent& event) -> void;

 private:
  static auto create_endpoint(std::uint16_t accept_port)
      -> std::unique_ptr<Pistache::Http::Endpoint>;

  std::unique_ptr<Pistache::Http::Endpoint> endpoint_;
  std::optional<CurrentVenue> current_venue_;
};

}  // namespace simulator::http

#endif  // SIMULATOR_HTTP_IH_SERVER_HPP_
