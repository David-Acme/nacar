import os

from conan import ConanFile
from conan.tools.cmake import CMake, CMakeToolchain, cmake_layout
from conan.tools.files import copy, get

required_conan_version = ">=2.0"


class LibUnibreakConan(ConanFile):
    name = "libunibreak"
    description = "libunibreak implements the Unicode line breaking algorithm (UAX #14) and word and grapheme boundaries (UAX #29)."
    license = "Zlib"
    url = "https://github.com/conan-io/conan-center-index"
    homepage = "https://github.com/adah1972/libunibreak"
    topics = ("unicode", "line-breaking", "uax-14", "text")
    package_type = "static-library"
    settings = "os", "arch", "compiler", "build_type"
    options = {"fPIC": [True, False]}
    default_options = {"fPIC": True}
    exports = "CMakeLists.txt"

    def config_options(self):
        if self.settings.os == "Windows":
            self.options.rm_safe("fPIC")

    def layout(self):
        cmake_layout(self, src_folder="src")

    def source(self):
        get(self, **self.conan_data["sources"][self.version], strip_root=True)
        copy(self, "CMakeLists.txt", src=self.recipe_folder, dst=self.source_folder)

    def generate(self):
        CMakeToolchain(self).generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        copy(self, "LICENCE", src=self.source_folder, dst=os.path.join(self.package_folder, "licenses"))
        cmake = CMake(self)
        cmake.install()

    def package_info(self):
        self.cpp_info.set_property("cmake_file_name", "libunibreak")
        self.cpp_info.set_property("cmake_target_name", "libunibreak::libunibreak")
        self.cpp_info.libs = ["unibreak"]
        self.cpp_info.includedirs = ["include"]
