#include <date/tz.h>
#include <fmt/format.h>
#include <gmock/gmock.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "cfg/api/cfg.hpp"
#include "core/tools/time.hpp"
#include "src/cfg_impl.hpp"

namespace simulator::cfg::test {
namespace {

using namespace ::testing;  // NOLINT

// NOLINTBEGIN(*magic-numbers*)

struct CfgConfiguration : public Test {
  constexpr static std::string_view Venue{"<venue>XETRA</venue>"};
  constexpr static std::string_view Quickfix{
      "<config>/simulator/cfg/configSim.txt</config>"};
  constexpr static std::string_view Generator{
      "<generator><enableTracing>true</enableTracing></generator>"};
  constexpr static std::string_view RestPort{"<http><port>9050</port></http>"};

  [[nodiscard]]
  auto load(std::initializer_list<std::string_view> elements) const
      -> ConfigurationImpl {
    std::ofstream file{path_};
    file << "<mktsimulator>" << RequiredElements;
    for (const auto element : elements) {
      file << element;
    }
    file << "</mktsimulator>";
    file.close();

    return ConfigurationImpl{path_.string()};
  }

  [[nodiscard]]
  static auto rest_port_element(std::string_view port) -> std::string {
    return fmt::format("<http><port>{}</port></http>", port);
  }

  [[nodiscard]]
  static auto now() -> core::tz_us {
    return core::get_current_tz_time(
        core::TzClock{date::current_zone()->name()});
  }

 private:
  auto TearDown() -> void override { std::filesystem::remove(path_); }

  [[nodiscard]]
  static auto unique_path() -> std::filesystem::path {
    const auto* test = UnitTest::GetInstance()->current_test_info();
    auto file_name =
        fmt::format("{}.{}.xml", test->test_suite_name(), test->name());
    std::ranges::replace(file_name, '/', '_');
    return std::filesystem::path{TempDir()} / file_name;
  }

  constexpr static std::string_view RequiredElements{
      "<database><name>simulator</name><user>user</user>"
      "<password>password</password><port>5432</port></database>"
      "<logger><level>info</level><maxSize>10</maxSize>"
      "<maxFiles>2</maxFiles></logger>"};

  std::filesystem::path path_ = unique_path();
};

TEST_F(CfgConfiguration, RejectsVenueWithRestPort) {
  ASSERT_THAT([&] { std::ignore = load({Venue, Quickfix, RestPort}); },
              ThrowsMessage<std::runtime_error>(
                  HasSubstr("cannot both be configured")));
}

TEST_F(CfgConfiguration, RequiresVenueWithoutRestPort) {
  ASSERT_THAT([&] { std::ignore = load({Quickfix}); },
              ThrowsMessage<std::runtime_error>(
                  StrEq(R"(Could not find "venue" token in configuration)")));
}

struct CfgAdminOnlyConfiguration : public CfgConfiguration {};

TEST_F(CfgAdminOnlyConfiguration, ReportsAbsentQuickfixConfiguration) {
  const auto configuration = load({RestPort});

  ASSERT_THAT(
      configuration.admin_only,
      Optional(Field(&AdminOnlyConfiguration::ignored_quickfix_configuration,
                     Eq(std::nullopt))));
}

TEST_F(CfgAdminOnlyConfiguration, ReportsPresentQuickfixConfiguration) {
  const auto configuration = load({RestPort, Quickfix});

  ASSERT_THAT(
      configuration.admin_only,
      Optional(Field(&AdminOnlyConfiguration::ignored_quickfix_configuration,
                     Optional(_))));
}

TEST_F(CfgAdminOnlyConfiguration, ReportsAbsentGeneratorConfiguration) {
  const auto configuration = load({RestPort});

  ASSERT_THAT(configuration.admin_only,
              Optional(Field(&AdminOnlyConfiguration::generator_configured,
                             IsFalse())));
}

TEST_F(CfgAdminOnlyConfiguration, ReportsPresentGeneratorConfiguration) {
  const auto configuration = load({RestPort, Generator});

  ASSERT_THAT(
      configuration.admin_only,
      Optional(Field(&AdminOnlyConfiguration::generator_configured, IsTrue())));
}

TEST_F(CfgAdminOnlyConfiguration, SetsStartTimeToLoadingTime) {
  const auto loading_started = now();
  const auto configuration = load({RestPort});
  const auto loading_finished = now();

  ASSERT_THAT(configuration.start_time,
              AllOf(Ge(loading_started), Le(loading_finished)));
}

struct CfgVenueInstanceConfiguration : public CfgConfiguration {};

TEST_F(CfgVenueInstanceConfiguration, RequiresQuickfixConfiguration) {
  ASSERT_THAT([&] { std::ignore = load({Venue}); },
              ThrowsMessage<std::runtime_error>(
                  StrEq(R"(Could not find "config" token in configuration)")));
}

TEST_F(CfgVenueInstanceConfiguration, IsNotAdminOnlyWithoutRestPort) {
  const auto configuration =
      load({Venue,
            Quickfix,
            "<http><checkApiVersion>true</checkApiVersion></http>"});

  ASSERT_THAT(configuration.admin_only, Eq(std::nullopt));
}

TEST_F(CfgVenueInstanceConfiguration, ReadsVenueName) {
  const auto configuration = load({Venue, Quickfix});

  ASSERT_THAT(configuration.venue.name, Eq("XETRA"));
}

TEST_F(CfgVenueInstanceConfiguration, SetsStartTimeToLoadingTime) {
  const auto loading_started = now();
  const auto configuration = load({Venue, Quickfix});
  const auto loading_finished = now();

  ASSERT_THAT(configuration.start_time,
              AllOf(Ge(loading_started), Le(loading_finished)));
}

struct CfgInvalidRestPort : public CfgConfiguration,
                            public WithParamInterface<std::string_view> {};

TEST_P(CfgInvalidRestPort, RejectsInvalidRestPort) {
  const std::string_view value = GetParam();

  ASSERT_THAT([&] { std::ignore = load({rest_port_element(value)}); },
              ThrowsMessage<std::runtime_error>(
                  AllOf(HasSubstr("port"), HasSubstr(std::string{value}))));
}

INSTANTIATE_TEST_SUITE_P(InvalidValues,
                         CfgInvalidRestPort,
                         Values("", "0", "65536", "abc", "9050abc", "90 50"));

struct CfgValidRestPort
    : public CfgConfiguration,
      public WithParamInterface<std::pair<std::string_view, std::uint16_t>> {};

TEST_P(CfgValidRestPort, ReadsRestPort) {
  const auto& [value, expected] = GetParam();

  const auto configuration = load({rest_port_element(value)});

  ASSERT_THAT(
      configuration.admin_only,
      Optional(Field(&AdminOnlyConfiguration::rest_port, Eq(expected))));
}

INSTANTIATE_TEST_SUITE_P(
    BoundaryValues,
    CfgValidRestPort,
    Values(std::make_pair(std::string_view{"1"}, std::uint16_t{1}),
           std::make_pair(std::string_view{"65535"}, std::uint16_t{65535})));

INSTANTIATE_TEST_SUITE_P(
    SurroundingWhitespace,
    CfgValidRestPort,
    Values(std::make_pair(std::string_view{" 9050 "}, std::uint16_t{9050}),
           std::make_pair(std::string_view{"\n\t\t9050\n\t"},
                          std::uint16_t{9050})));

// NOLINTEND(*magic-numbers*)

}  // namespace
}  // namespace simulator::cfg::test
