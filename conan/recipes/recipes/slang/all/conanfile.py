import os

from conan import ConanFile
from conan.errors import ConanInvalidConfiguration
from conan.tools.files import copy, get


required_conan_version = ">=2"


class SlangConan(ConanFile):
    name = "slang"
    description = "Slang shading language compiler (slangc), packaged for the build machine"
    topics = ("shader", "slang", "spirv", "compiler")
    url = "https://github.com/conan-io/conan-center-index"
    homepage = "https://shader-slang.org"
    license = "Apache-2.0 WITH LLVM-exception"
    package_type = "application"
    settings = "os", "arch"
    no_copy_source = True

    @property
    def _platform_key(self):
        platforms = {
            ("Linux", "x86_64"): "linux-x86_64",
            ("Linux", "armv8"): "linux-aarch64",
            ("Windows", "x86_64"): "windows-x86_64",
            ("Windows", "armv8"): "windows-aarch64",
            ("Macos", "armv8"): "macos-aarch64",
            ("Macos", "x86_64"): "macos-x86_64",
        }
        key = platforms.get((str(self.settings.os), str(self.settings.arch)))
        if key is None:
            raise ConanInvalidConfiguration(
                f"{self.ref} has no official release for {self.settings.os} {self.settings.arch}")
        return key

    def build(self):
        get(self, **self.conan_data["sources"][self.version][self._platform_key], strip_root=False)

    def package(self):
        copy(self, "bin/*", src=self.build_folder, dst=self.package_folder)
        copy(self, "lib/*", src=self.build_folder, dst=self.package_folder)
        copy(self, "LICENSE", src=self.build_folder, dst=os.path.join(self.package_folder, "licenses"))

    def package_info(self):
        bindir = os.path.join(self.package_folder, "bin")
        self.cpp_info.bindirs = ["bin"]
        self.cpp_info.libdirs = []
        self.buildenv_info.prepend_path("PATH", bindir)
