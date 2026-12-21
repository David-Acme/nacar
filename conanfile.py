from conan import ConanFile
from conan.tools.apple import is_apple_os


class NacarConan(ConanFile):
    settings = "os", "arch", "compiler", "build_type"
    generators = "CMakeDeps", "CMakeToolchain"

    def build_requirements(self):
        if self.settings.os in ("Linux", "Windows", "Macos"):
            self.tool_requires("slang/2026.24.1")
        if self.settings.os == "Windows":
            self.tool_requires("dxc/1.10.2611")
            self.tool_requires("spirv-tools/1.4.357.0")

    def requirements(self):
        self.requires("tl-expected/1.2.0")
        self.requires("fmt/12.2.1")
        self.requires("utf8proc/2.12.0")
        self.requires("fast_float/8.4.0")
        self.requires("yoga/3.2.0-nacar.1")
        self.requires("yyjson/0.12.0")
        self.requires("tomlplusplus/3.5.1")
        self.requires("harfbuzz/15.0.0")
        self.requires("freetype/2.15.0")
        self.requires("sheenbidi/3.1.0")
        self.requires("libunibreak/8.0.1")
        self.test_requires("catch2/3.16.1")
        if self.settings.os in ("Linux", "Windows", "Macos"):
            self.requires("sdl/3.4.22")

    def configure(self):
        for name in ("with_freetype", "with_glib", "with_icu", "with_subset",
                     "with_png", "with_zlib"):
            setattr(self.options["harfbuzz"], name, False)
        for name in ("with_brotli", "with_bzip2", "with_png", "with_zlib"):
            setattr(self.options["freetype"], name, False)
        if is_apple_os(self):
            self.options["harfbuzz"].with_coretext = False
        if self.settings.os == "Windows":
            for name in ("with_gdi", "with_uniscribe", "with_directwrite"):
                setattr(self.options["harfbuzz"], name, False)
        if self.settings.os not in ("Linux", "Windows", "Macos"):
            return
        sdl = self.options["sdl"]
        for name in ("audio", "camera", "render", "joystick", "haptic",
                     "hidapi", "power", "sensor", "dialog", "tray", "opengl",
                     "opengles"):
            setattr(sdl, name, False)
        sdl.gpu = True
        sdl.vulkan = self.settings.os != "Macos"
        if self.settings.os == "Linux":
            for name in ("wayland", "dbus", "libudev"):
                setattr(sdl, name, False)
        if self.settings.os == "Windows":
            sdl.directx = True
        if self.settings.os == "Macos":
            sdl.metal = True
