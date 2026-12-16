#include "ih/marshalling/json/resume.hpp"

#include <rapidjson/document.h>

#include <chrono>
#include <optional>
#include <regex>
#include <stdexcept>
#include <string>
#include <string_view>

namespace simulator::http::json {
namespace {

using namespace std::chrono_literals;

[[nodiscard]]
auto find_member(const rapidjson::Value& object, const char* key)
    -> const rapidjson::Value* {
  const auto member = object.FindMember(key);
  return member != object.MemberEnd() ? &member->value : nullptr;
}

[[nodiscard]]
auto parse_time_of_day(std::string_view text)
    -> std::optional<std::chrono::seconds> {
  static const std::regex time_of_day{
      R"(([0-9]{2}):([0-5][0-9])(?::([0-5][0-9]))?)"};

  std::match_results<std::string_view::const_iterator> match;
  if (!std::regex_match(text.begin(), text.end(), match, time_of_day)) {
    return std::nullopt;
  }

  const std::chrono::seconds time =
      std::chrono::hours{std::stoi(match[1].str())} +
      std::chrono::minutes{std::stoi(match[2].str())} +
      std::chrono::seconds{match[3].matched ? std::stoi(match[3].str()) : 0};
  return time <= 24h ? std::make_optional(time) : std::nullopt;
}

[[nodiscard]]
auto is_auction_requested(const rapidjson::Value& body) -> bool {
  const auto* const auction = find_member(body, "auction");
  if (auction == nullptr) {
    return false;
  }
  if (!auction->IsBool()) {
    throw std::invalid_argument{R"("auction" must be a boolean)"};
  }
  return auction->GetBool();
}

[[nodiscard]]
auto read_end_time(const rapidjson::Value& value) -> std::chrono::seconds {
  const auto end_time =
      value.IsString()
          ? parse_time_of_day({value.GetString(), value.GetStringLength()})
          : std::nullopt;
  if (!end_time.has_value()) {
    throw std::invalid_argument{
        R"("auctionEndTime" must be a time of day in HH:MM or HH:MM:SS )"
        "format, not later than 24:00"};
  }
  return *end_time;
}

[[nodiscard]]
auto read_end_time_range(const rapidjson::Value& value)
    -> std::chrono::minutes {
  if (!value.IsInt() || value.GetInt() < 0) {
    throw std::invalid_argument{
        R"("auctionEndTimeRange" must be a non-negative integer number of )"
        "minutes"};
  }
  return std::chrono::minutes{value.GetInt()};
}

}  // namespace

auto ResumeUnmarshaller::unmarshall(std::string_view json,
                                    protocol::ResumePhaseRequest& request)
    -> void {
  rapidjson::Document document;
  document.Parse(json.data(), json.size());
  if (!document.IsObject()) {
    throw std::runtime_error{"failed to parse Resume JSON object"};
  }

  const auto* const end_time = find_member(document, "auctionEndTime");
  const auto* const end_time_range =
      find_member(document, "auctionEndTimeRange");

  if (!is_auction_requested(document)) {
    if (end_time != nullptr || end_time_range != nullptr) {
      throw std::invalid_argument{
          R"("auctionEndTime" and "auctionEndTimeRange" are allowed only )"
          R"(when "auction" is true)"};
    }
    request.auction = std::nullopt;
    return;
  }

  if (end_time == nullptr) {
    throw std::invalid_argument{R"(missing required field "auctionEndTime")"};
  }
  request.auction = protocol::ResumePhaseRequest::Auction{
      .end_time = read_end_time(*end_time),
      .end_time_range = end_time_range != nullptr
                            ? read_end_time_range(*end_time_range)
                            : std::chrono::minutes{0}};
}

}  // namespace simulator::http::json
