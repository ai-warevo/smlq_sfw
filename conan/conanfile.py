from conan import ConanFile
from conan.tools.cmake import CMakeToolchain, CMakeDeps


class SmlqSfwConan(ConanFile):
    name = "smlq_sfw"
    settings = "os", "compiler", "build_type", "arch"

    def requirements(self):
        self.requires("aw-tpl/[*]")
        self.requires("aw-tobus/[*]")
        self.requires("fmt/12.1.0")
        self.requires("spdlog/1.17.0")
        self.requires("catch2/3.16.1")
        self.requires("nlohmann_json/3.12.0")

    def generate(self):
        tc = CMakeToolchain(self)
        tc.generate()
        CMakeDeps(self).generate()
