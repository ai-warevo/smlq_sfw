import os

from conan import ConanFile
from conan.tools.cmake import CMake, CMakeToolchain, cmake_layout
from conan.tools.files import get, replace_in_file


class TdlibConan(ConanFile):
    name = "tdlib"
    version = "1.8.71"
    license = "BSL-1.0"
    url = "https://github.com/tdlib/td"
    description = "Cross-platform library for building Telegram clients"

    settings = "os", "compiler", "build_type", "arch"
    options = {"shared": [True, False], "fPIC": [True, False]}
    default_options = {"shared": False, "fPIC": True}

    def config_options(self):
        if self.settings.os == "Windows":
            del self.options.fPIC

    def requirements(self):
        if self.settings.os == "Windows":
            self.requires("openssl/3.3.2")
            self.requires("zlib/1.3.1")

    def build_requirements(self):
        if self.settings.os == "Windows":
            self.tool_requires("gperf/3.1")

    def layout(self):
        cmake_layout(self)

    def source(self):
        get(
            self,
            "https://github.com/tdlib/td/archive/d18edaa2992e9caf2968d44b5fb8bec52ebd1e66.tar.gz",
            sha256="8b3e5b7f2c81dd2f9db7d57fa4b0ce33f7d5f91311cb3bdaab72875c1c802781",
            strip_root=True,
        )
        cmake_lists = os.path.join(self.source_folder, "CMakeLists.txt")
        replace_in_file(
            self,
            cmake_lists,
            "add_subdirectory(benchmark)",
            "# add_subdirectory(benchmark)"
        )
        replace_in_file(
            self,
            cmake_lists,
            "set(INSTALL_STATIC_TARGETS tdjson_static TdJsonStatic tdjson_private",
            "set(INSTALL_STATIC_TARGETS",
        )

    def generate(self):
        toolchain = CMakeToolchain(self)
        if self.settings.os == "Windows":
            openssl_root = self.dependencies["openssl"].package_folder.replace("\\", "/")
            zlib_root = self.dependencies["zlib"].package_folder.replace("\\", "/")
            toolchain.variables["CMAKE_PREFIX_PATH"] = f"{openssl_root};{zlib_root}"
            toolchain.variables["OPENSSL_ROOT_DIR"] = openssl_root
            toolchain.variables["OPENSSL_USE_STATIC_LIBS"] = True
        toolchain.blocks["cppstd"].enabled = False
        toolchain.variables["CMAKE_CXX_STANDARD"] = 17
        toolchain.variables["CMAKE_CXX_STANDARD_REQUIRED"] = True
        toolchain.generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure(
            variables={
                "TD_ENABLE_JNI": False,
                "TD_ENABLE_DOTNET": False,
                "TD_INSTALL_STATIC_LIBRARIES": True,
                "TD_INSTALL_SHARED_LIBRARIES": False,
                "BUILD_TESTING": False,
                "CMAKE_POSITION_INDEPENDENT_CODE": self.options.get_safe("fPIC", True),
                "CMAKE_POLICY_VERSION_MINIMUM": "3.5",
                "TD_GIT_COMMIT_HASH": "d18edaa2992e9caf2968d44b5fb8bec52ebd1e66",
            }
        )
        cmake.build(target="tdclient")
        # cmake.build(target="tdjson_static")

    def package(self):
        self.run(f'cmake --install "{self.build_folder}" --config {self.settings.build_type}')

    def package_info(self):
        self.cpp_info.set_property("cmake_find_mode", "none")
        self.cpp_info.builddirs.append(os.path.join("lib", "cmake", "Td"))
