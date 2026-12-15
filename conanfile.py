from conan import ConanFile


class NacarConan(ConanFile):
    settings = "os", "arch", "compiler", "build_type"
    generators = "CMakeDeps", "CMakeToolchain"

    def requirements(self):
        self.requires("tl-expected/1.2.0")
        self.requires("fmt/12.2.1")
        self.requires("utf8proc/2.12.0")
        self.requires("fast_float/8.4.0")
        self.requires("yoga/3.2.0")
        self.requires("yyjson/0.12.0")
        self.test_requires("catch2/3.16.1")
        if self.settings.os in ("Linux", "Windows", "Macos"):
            self.requires("sdl/3.4.16")

    def configure(self):
        if self.settings.os not in ("Linux", "Windows", "Macos"):
            return
        sdl = self.options["sdl"]
        for name in ("audio", "camera", "gpu", "render", "joystick", "haptic",
                     "hidapi", "power", "sensor", "dialog", "tray", "opengl",
                     "opengles", "vulkan"):
            setattr(sdl, name, False)
        if self.settings.os == "Linux":
            for name in ("x11", "wayland", "dbus", "libudev"):
                setattr(sdl, name, False)
        if self.settings.os == "Windows":
            sdl.directx = False
        if self.settings.os == "Macos":
            sdl.metal = False
