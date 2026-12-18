from conan import ConanFile


class MarketSimulatorConan(ConanFile):
    settings = "os", "arch", "compiler", "build_type"
    generators = "CMakeDeps"
    default_options = {
        "date/*:header_only": False,
        "date/*:use_system_tz_db": True,
        "quickfix/*:with_ssl": True,
    }

    def requirements(self):
        self.requires("cpp-httplib/0.11.3")
        self.requires("date/3.0.1")
        self.requires("tl-expected/20190710")
        self.requires("tl-function-ref/1.0.0")
        # spdlog asks for fmt 10: force 11 on the whole graph, as Conan 1 did.
        self.requires("fmt/11.0.2", force=True)
        self.requires("gtest/1.13.0")
        self.requires("benchmark/1.8.3")
        self.requires("libpqxx/7.7.5")
        self.requires("libzip/1.11.1")
        self.requires("pistache/0.0.5")
        self.requires("quickfix/1.16.0")
        self.requires("rapidjson/cci.20230929")
        self.requires("spdlog/1.14.1")
        self.requires("tinyxml2/9.0.0")
        self.requires("vincentlaucsb-csv-parser/2.1.3")
        self.requires("ms-gsl/4.0.0")
