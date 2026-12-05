from conan import ConanFile
from conan.tools.cmake import CMakeToolchain, CMakeDeps


class SmlqSfwConan(ConanFile):
    name = "smlq_sfw"
    settings = "os", "compiler", "build_type", "arch"

    def requirements(self):
        self.requires("aw_tpl/[*]")
        self.requires("aw_tobus/[*]")
        self.requires("tdlib/1.8.71")
        self.requires("fmt/12.1.0")
        self.requires("spdlog/1.17.0")
        self.requires("catch2/3.16.1")
        self.requires("nlohmann_json/3.12.0")
        self.requires("prometheus-cpp/1.3.0")
        self.requires("ctre/3.11.0")

    def configure(self):
        # Pull-only exposer: no push gateway, no zlib compression.
        self.options["prometheus-cpp"].with_push = False
        self.options["prometheus-cpp"].with_compression = False

    def generate(self):
        tc = CMakeToolchain(self)
        # No root CMakeUserPresets.json: CMakePresets.json's base preset loads conan_toolchain.cmake from
        # build/<preset>/ directly, so nothing reads Conan's include of its own "conan-debug" preset. Left in place,
        # that file names whichever build/<preset>/ was installed last, and CMake refuses every `cmake --preset`
        # while the file it includes is missing (scripts/deps.py removes one left over from before this).
        tc.user_presets_path = None
        tc.generate()
        CMakeDeps(self).generate()
