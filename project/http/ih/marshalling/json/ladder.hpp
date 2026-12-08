#ifndef SIMULATOR_HTTP_IH_MARSHALLING_JSON_LADDER_HPP_
#define SIMULATOR_HTTP_IH_MARSHALLING_JSON_LADDER_HPP_

#include <string>
#include <string_view>

#include "protocol/admin/ladder.hpp"

namespace simulator::http::json {

struct LadderPublication {
  std::string venue_id;
  protocol::LadderPublicationRequest request;
};

class LadderUnmarshaller {
 public:
  static auto unmarshall(std::string_view json, LadderPublication& dest)
      -> void;
};

}  // namespace simulator::http::json

#endif  // SIMULATOR_HTTP_IH_MARSHALLING_JSON_LADDER_HPP_
