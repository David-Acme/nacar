from conan import ConanFile


class FixtureConan(ConanFile):
    def requirements(self):
        self.requires("fmt/12.2.1")
        self.test_requires("catch2/3.16.1")
        if self.settings.os == "Windows":
            self.requires("sdl/3.4.16")
