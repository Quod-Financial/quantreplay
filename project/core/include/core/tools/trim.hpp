#ifndef SIMULATOR_CORE_TOOLS_TRIM_HPP_
#define SIMULATOR_CORE_TOOLS_TRIM_HPP_

#include <string_view>

namespace simulator::core {

inline constexpr std::string_view Whitespaces{" \t\n\v\f\r"};

[[nodiscard]]
constexpr auto trim(std::string_view text,
                    std::string_view characters = Whitespaces)
    -> std::string_view {
  const auto first = text.find_first_not_of(characters);
  if (first == std::string_view::npos) {
    return {};
  }
  const auto last = text.find_last_not_of(characters);
  return text.substr(first, last - first + 1);
}

}  // namespace simulator::core

#endif  // SIMULATOR_CORE_TOOLS_TRIM_HPP_
