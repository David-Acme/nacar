import os

from conan import ConanFile
from conan.errors import ConanException, ConanInvalidConfiguration
from conan.tools.cmake import CMake, CMakeToolchain, cmake_layout
from conan.tools.files import copy, get


required_conan_version = ">=2"


class DxcConan(ConanFile):
    name = "dxc"
    description = "DirectX Shader Compiler: dxcompiler and the DXIL validator that signs containers, built from source for slangc"
    topics = ("hlsl", "dxil", "shader", "compiler", "directx")
    url = "https://github.com/conan-io/conan-center-index"
    homepage = "https://github.com/microsoft/DirectXShaderCompiler"
    license = "NCSA AND Apache-2.0 WITH LLVM-exception AND MIT AND BSD-3-Clause AND ISC AND LicenseRef-Public-Domain"
    package_type = "application"
    settings = "os", "arch", "compiler", "build_type"
    no_copy_source = False

    @property
    def _shared_libraries(self):
        if self.settings.os == "Windows":
            return ["dxcompiler.dll", "dxil.dll"]
        return ["libdxcompiler.so", "libdxil.so"]

    def package_id(self):
        del self.info.settings.build_type
        del self.info.settings.compiler.cppstd

    def validate(self):
        if str(self.settings.os) not in ("Linux", "Windows"):
            raise ConanInvalidConfiguration(f"{self.ref} is built for Linux and Windows hosts only")
        if str(self.settings.arch) not in ("x86_64", "armv8"):
            raise ConanInvalidConfiguration(f"{self.ref} has no build for {self.settings.arch}")

    def layout(self):
        cmake_layout(self, src_folder="src")

    def build_requirements(self):
        self.tool_requires("cmake/4.5.0")
        self.tool_requires("ninja/1.13.2")

    def source(self):
        data = self.conan_data["sources"][self.version]
        get(self, url=data["url"], sha256=data["sha256"], strip_root=True)
        for path, entry in data["submodules"].items():
            get(self, url=entry["url"], sha256=entry["sha256"],
                destination=os.path.join(self.source_folder, path), strip_root=True)

    def generate(self):
        tc = CMakeToolchain(self, generator="Ninja")
        tc.blocks.remove("cppstd")
        tc.generate()

    def build(self):
        cmake = CMake(self)
        predefined = os.path.join(self.source_folder, "cmake", "caches", "PredefinedParams.cmake")
        cmake.configure(cli_args=[
            "-C", predefined,
            "-DHLSL_DISABLE_SOURCE_GENERATION=ON",
            "-DCLANG_FORMAT_EXE=",
            "-DCMAKE_BUILD_TYPE=Release",
            "-DLLVM_INCLUDE_TESTS=OFF",
            "-DHLSL_INCLUDE_TESTS=OFF",
            "-DSPIRV_BUILD_TESTS=OFF",
            "-DCLANG_INCLUDE_TESTS=OFF",
            "-DHLSL_BUILD_DXILCONV=OFF",
            "-DWITH_POLLY=OFF",
            "-DLLVM_ENABLE_ZLIB=OFF",
            "-DLLVM_ENABLE_LIBXML2=OFF",
            "-DLLVM_ENABLE_ASSERTIONS=OFF",
            "-DLLVM_PARALLEL_LINK_JOBS=1",
            "-DLLVM_INCLUDE_DOCS=OFF",
            "-DLLVM_INCLUDE_EXAMPLES=OFF",
            "-DCMAKE_EXPORT_COMPILE_COMMANDS=OFF",
        ])
        cmake.build(cli_args=["--target", "dxcompiler", "dxildll", "dxv"])

    def package(self):
        copy(self, "LICENSE.TXT", src=self.source_folder, dst=os.path.join(self.package_folder, "licenses"))
        copy(self, "ThirdPartyNotices.txt", src=self.source_folder, dst=os.path.join(self.package_folder, "licenses"))
        for name in self._shared_libraries:
            if not copy(self, f"**/{name}", src=self.build_folder, dst=os.path.join(self.package_folder, "bin"), keep_path=False):
                raise ConanException(f"dxc: {name} was not found under the build folder")
        copy(self, "dxv*", src=os.path.join(self.build_folder, "bin"), dst=os.path.join(self.package_folder, "bin"), keep_path=False)

    def package_info(self):
        bindir = os.path.join(self.package_folder, "bin")
        self.cpp_info.libdirs = []
        self.buildenv_info.prepend_path("PATH", bindir)
        if self.settings.os == "Linux":
            self.buildenv_info.prepend_path("LD_LIBRARY_PATH", bindir)
