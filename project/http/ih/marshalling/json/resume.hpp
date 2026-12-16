#ifndef SIMULATOR_HTTP_IH_MARSHALLING_JSON_RESUME_HPP_
#define SIMULATOR_HTTP_IH_MARSHALLING_JSON_RESUME_HPP_

#include <string_view>

#include "protocol/admin/trading_phase.hpp"

namespace simulator::http::json {

class ResumeUnmarshaller {
 public:
  static auto unmarshall(std::string_view json,
                         protocol::ResumePhaseRequest& request) -> void;
};

}  // namespace simulator::http::json

#endif  // SIMULATOR_HTTP_IH_MARSHALLING_JSON_RESUME_HPP_
